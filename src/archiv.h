/*
 * archiv.h - Batch archive (.wza): all files of a batch folder, lossless in one file
 *
 * Export (GET /sitzung/archiv) writes it, import (POST /sitzung/import) reads it piece by piece,
 * just as the data arrives over WLAN - the file never has to fit into RAM.
 *
 * Layout (little-endian):
 *   Header 16 bytes: 0 magic "WZA1" | 4 version u16 | 6 files u16 | 8 sum u32 (sum of the file sizes)
 *                    12 id u16 (batch number at export) | 14 unused (0)
 *   per file:        name char[16] (padded with '\0', [a-z0-9._]) | size u32 | content | crc32 u32 over the content
 * Nothing follows after the last file.
 *
 * No Arduino dependency (tests/host). Which names and sizes are allowed is checked by the sink
 * (sitzungen.cpp); the reader only checks the layout and the checksums.
 */
#pragma once

#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "pruefsumme.h"

constexpr uint32_t ARCHIVE_MAGIC   = 0x31415A57UL;   // "WZA1"
constexpr uint16_t ARCHIVE_VERSION = 1;
constexpr size_t   ARCHIVE_HEADER    = 16;
constexpr size_t   ARCHIVE_NAME    = 16;             // name including '\0'
constexpr size_t   ARCHIVE_ENTRY = ARCHIVE_NAME + 4;

// Receiver of the files read; false aborts the import (ArchiveError::TARGET)
class ArchiveSink {
 public:
  virtual bool header(uint16_t id, uint16_t files, uint32_t sum) = 0;
  virtual bool beginFile(const char *name, uint32_t size) = 0;
  virtual bool data(const uint8_t *p, size_t n) = 0;
  virtual bool end() = 0;                          // file complete, checksum matches
 protected:
  ~ArchiveSink() = default;
};

enum class ArchiveError : uint8_t { NO_ERROR, FORMAT, VERSION, NAME, LENGTH, CHECKSUM, TARGET, INCOMPLETE, TOO_LONG };

inline const char *archiveErrorText(ArchiveError f) {
  switch (f) {
    case ArchiveError::NO_ERROR:         return "kein Fehler";
    case ArchiveError::FORMAT:         return "keine Los-Archivdatei (.wza)";
    case ArchiveError::VERSION:        return "Archivversion unbekannt (neuere Firmware?)";
    case ArchiveError::NAME:           return "ungueltiger Dateiname im Archiv";
    case ArchiveError::LENGTH:         return "Dateigroessen passen nicht zum Archivkopf";
    case ArchiveError::CHECKSUM:     return "Pruefsumme falsch (Datei beschaedigt)";
    case ArchiveError::TARGET:           return "Speichern abgelehnt";
    case ArchiveError::INCOMPLETE: return "Archiv unvollstaendig";
    case ArchiveError::TOO_LONG:        return "Daten nach dem Archivende";
  }
  return "?";
}

inline void archivePutU16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
inline void archivePutU32(uint8_t *p, uint32_t v) { for (int i = 0; i < 4; i++) p[i] = (uint8_t)(v >> (8 * i)); }
inline uint16_t archiveGetU16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
inline uint32_t archiveGetU32(const uint8_t *p) {
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

// Name allowed? 1..15 characters from [a-z0-9._], not starting with '.' (no "..", no paths)
inline bool archiveNameOk(const char *name) {
  size_t n = 0;
  for (; n < ARCHIVE_NAME && name[n]; n++) {
    const char c = name[n];
    if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' || c == '_')) return false;
  }
  return n >= 1 && n < ARCHIVE_NAME && name[0] != '.';
}

inline void archiveWriteHeader(uint8_t k[ARCHIVE_HEADER], uint16_t id, uint16_t files, uint32_t sum) {
  memset(k, 0, ARCHIVE_HEADER);
  archivePutU32(k, ARCHIVE_MAGIC);
  archivePutU16(k + 4, ARCHIVE_VERSION);
  archivePutU16(k + 6, files);
  archivePutU32(k + 8, sum);
  archivePutU16(k + 12, id);
}

// false: name cannot be archived
inline bool archiveWriteEntry(uint8_t e[ARCHIVE_ENTRY], const char *name, uint32_t size) {
  if (!archiveNameOk(name)) return false;
  memset(e, 0, ARCHIVE_ENTRY);
  memcpy(e, name, strlen(name));
  archivePutU32(e + ARCHIVE_NAME, size);
  return true;
}

// Reads an archive in pieces of any size
class ArchiveReader {
 public:
  void start(ArchiveSink *z) {
    target = z; state = HEADER; err = ArchiveError::NO_ERROR; bufN = 0; remaining = 0; sumLeft = 0; filesLeft = 0;
  }

  // false: error (error()), further data is ignored
  bool write(const uint8_t *p, size_t n) {
    while (n && err == ArchiveError::NO_ERROR) {
      if (state == DONE) { err = ArchiveError::TOO_LONG; break; }
      if (state == DATA) {
        const size_t m = n < remaining ? n : (size_t)remaining;
        crc = crc32Update(crc, p, m);
        if (!target->data(p, m)) { err = ArchiveError::TARGET; break; }
        p += m; n -= m; remaining -= (uint32_t)m;
        if (!remaining) state = CRC;
        continue;
      }
      const size_t wanted = state == HEADER ? ARCHIVE_HEADER : state == ENTRY ? ARCHIVE_ENTRY : 4;
      while (n && bufN < wanted) { buf[bufN++] = *p++; n--; }
      if (bufN == wanted) { bufN = 0; pieceDone(); }
    }
    return err == ArchiveError::NO_ERROR;
  }

  // after the last piece: true = complete and without errors
  bool done() {
    if (err == ArchiveError::NO_ERROR && state != DONE) err = ArchiveError::INCOMPLETE;
    return err == ArchiveError::NO_ERROR;
  }

  ArchiveError error() const { return err; }
  uint16_t     filesOpen() const { return filesLeft; }

 private:
  enum State : uint8_t { HEADER, ENTRY, DATA, CRC, DONE };

  void pieceDone() {
    if (state == HEADER) {
      if (archiveGetU32(buf) != ARCHIVE_MAGIC) { err = ArchiveError::FORMAT; return; }
      if (archiveGetU16(buf + 4) != ARCHIVE_VERSION) { err = ArchiveError::VERSION; return; }
      filesLeft = archiveGetU16(buf + 6);
      sumLeft   = archiveGetU32(buf + 8);
      if (!target->header(archiveGetU16(buf + 12), filesLeft, sumLeft)) { err = ArchiveError::TARGET; return; }
      nextFile();
    } else if (state == ENTRY) {
      char name[ARCHIVE_NAME];
      memcpy(name, buf, ARCHIVE_NAME);
      if (name[ARCHIVE_NAME - 1] != '\0' || !archiveNameOk(name)) { err = ArchiveError::NAME; return; }
      remaining = archiveGetU32(buf + ARCHIVE_NAME);
      if (remaining > sumLeft) { err = ArchiveError::LENGTH; return; }
      sumLeft -= remaining;
      if (!target->beginFile(name, remaining)) { err = ArchiveError::TARGET; return; }
      crc = CRC32_START;
      state = remaining ? DATA : CRC;
    } else {                                                  // CRC
      if ((crc ^ CRC32_START) != archiveGetU32(buf)) { err = ArchiveError::CHECKSUM; return; }
      if (!target->end()) { err = ArchiveError::TARGET; return; }
      filesLeft--;
      nextFile();
    }
  }

  void nextFile() {
    if (filesLeft) { state = ENTRY; return; }
    if (sumLeft) { err = ArchiveError::LENGTH; return; }   // header promises more data
    state = DONE;
  }

  ArchiveSink  *target = nullptr;
  State      state = HEADER;
  ArchiveError err = ArchiveError::NO_ERROR;
  uint8_t      buf[ARCHIVE_ENTRY];
  size_t       bufN = 0;
  uint32_t     remaining = 0, sumLeft = 0, crc = 0;
  uint16_t     filesLeft = 0;
};
