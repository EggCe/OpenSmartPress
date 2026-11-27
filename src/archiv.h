/*
 * archiv.h - Los-Archiv (.wza): alle Dateien eines Sitzungsordners verlustfrei in einer Datei
 *
 * Export (GET /sitzung/archiv) schreibt es, Import (POST /sitzung/import) liest es stückweise,
 * so wie die Daten aus dem WLAN kommen - die Datei muss nie ganz in den RAM.
 *
 * Aufbau (little-endian):
 *   Kopf 16 Byte:  0 magic "WZA1" | 4 version u16 | 6 dateien u16 | 8 summe u32 (Summe der Dateigrößen)
 *                  12 id u16 (Nummer des Loses beim Export) | 14 frei (0)
 *   je Datei:      name char[16] (mit '\0' aufgefüllt, [a-z0-9._]) | groesse u32 | Inhalt | crc32 u32 über den Inhalt
 * Nach der letzten Datei folgt nichts mehr.
 *
 * Ohne Arduino-Abhängigkeit (tests/host). Welche Namen und Größen erlaubt sind, prüft das Ziel
 * (sitzungen.cpp); der Leser prüft nur den Aufbau und die Prüfsummen.
 */
#pragma once

#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "pruefsumme.h"

constexpr uint32_t ARCHIV_MAGIC   = 0x31415A57UL;   // "WZA1"
constexpr uint16_t ARCHIV_VERSION = 1;
constexpr size_t   ARCHIV_KOPF    = 16;
constexpr size_t   ARCHIV_NAME    = 16;             // Name einschließlich '\0'
constexpr size_t   ARCHIV_EINTRAG = ARCHIV_NAME + 4;

// Empfänger der gelesenen Dateien; false bricht den Import ab (ArchivFehler::ZIEL)
class ArchivZiel {
 public:
  virtual bool kopf(uint16_t id, uint16_t dateien, uint32_t summe) = 0;
  virtual bool beginn(const char *name, uint32_t groesse) = 0;
  virtual bool daten(const uint8_t *p, size_t n) = 0;
  virtual bool ende() = 0;                          // Datei vollständig, Prüfsumme stimmt
 protected:
  ~ArchivZiel() = default;
};

enum class ArchivFehler : uint8_t { KEINER, FORMAT, VERSION, NAME, LAENGE, PRUEFSUMME, ZIEL, UNVOLLSTAENDIG, ZU_LANG };

inline const char *archivFehlerText(ArchivFehler f) {
  switch (f) {
    case ArchivFehler::KEINER:         return "kein Fehler";
    case ArchivFehler::FORMAT:         return "keine Los-Archivdatei (.wza)";
    case ArchivFehler::VERSION:        return "Archivversion unbekannt (neuere Firmware?)";
    case ArchivFehler::NAME:           return "ungueltiger Dateiname im Archiv";
    case ArchivFehler::LAENGE:         return "Dateigroessen passen nicht zum Archivkopf";
    case ArchivFehler::PRUEFSUMME:     return "Pruefsumme falsch (Datei beschaedigt)";
    case ArchivFehler::ZIEL:           return "Speichern abgelehnt";
    case ArchivFehler::UNVOLLSTAENDIG: return "Archiv unvollstaendig";
    case ArchivFehler::ZU_LANG:        return "Daten nach dem Archivende";
  }
  return "?";
}

inline void archivU16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
inline void archivU32(uint8_t *p, uint32_t v) { for (int i = 0; i < 4; i++) p[i] = (uint8_t)(v >> (8 * i)); }
inline uint16_t archivLiesU16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
inline uint32_t archivLiesU32(const uint8_t *p) {
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

// Name erlaubt? 1..15 Zeichen aus [a-z0-9._], nicht mit '.' beginnend (kein "..", keine Pfade)
inline bool archivNameOk(const char *name) {
  size_t n = 0;
  for (; n < ARCHIV_NAME && name[n]; n++) {
    const char c = name[n];
    if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' || c == '_')) return false;
  }
  return n >= 1 && n < ARCHIV_NAME && name[0] != '.';
}

inline void archivKopfSchreiben(uint8_t k[ARCHIV_KOPF], uint16_t id, uint16_t dateien, uint32_t summe) {
  memset(k, 0, ARCHIV_KOPF);
  archivU32(k, ARCHIV_MAGIC);
  archivU16(k + 4, ARCHIV_VERSION);
  archivU16(k + 6, dateien);
  archivU32(k + 8, summe);
  archivU16(k + 12, id);
}

// false: Name nicht archivierbar
inline bool archivEintragSchreiben(uint8_t e[ARCHIV_EINTRAG], const char *name, uint32_t groesse) {
  if (!archivNameOk(name)) return false;
  memset(e, 0, ARCHIV_EINTRAG);
  memcpy(e, name, strlen(name));
  archivU32(e + ARCHIV_NAME, groesse);
  return true;
}

// Liest ein Archiv in beliebig großen Stücken
class ArchivLeser {
 public:
  void start(ArchivZiel *z) {
    ziel = z; zustand = KOPF; fehl = ArchivFehler::KEINER; pufN = 0; rest = 0; summeRest = 0; dateienRest = 0;
  }

  // false: Fehler (fehler()), weitere Daten werden ignoriert
  bool schreiben(const uint8_t *p, size_t n) {
    while (n && fehl == ArchivFehler::KEINER) {
      if (zustand == FERTIG) { fehl = ArchivFehler::ZU_LANG; break; }
      if (zustand == DATEN) {
        const size_t m = n < rest ? n : (size_t)rest;
        crc = crc32Weiter(crc, p, m);
        if (!ziel->daten(p, m)) { fehl = ArchivFehler::ZIEL; break; }
        p += m; n -= m; rest -= (uint32_t)m;
        if (!rest) zustand = CRC;
        continue;
      }
      const size_t soll = zustand == KOPF ? ARCHIV_KOPF : zustand == EINTRAG ? ARCHIV_EINTRAG : 4;
      while (n && pufN < soll) { puf[pufN++] = *p++; n--; }
      if (pufN == soll) { pufN = 0; stueckFertig(); }
    }
    return fehl == ArchivFehler::KEINER;
  }

  // nach dem letzten Stück: true = vollständig und fehlerfrei
  bool fertig() {
    if (fehl == ArchivFehler::KEINER && zustand != FERTIG) fehl = ArchivFehler::UNVOLLSTAENDIG;
    return fehl == ArchivFehler::KEINER;
  }

  ArchivFehler fehler() const { return fehl; }
  uint16_t     dateienOffen() const { return dateienRest; }

 private:
  enum Zustand : uint8_t { KOPF, EINTRAG, DATEN, CRC, FERTIG };

  void stueckFertig() {
    if (zustand == KOPF) {
      if (archivLiesU32(puf) != ARCHIV_MAGIC) { fehl = ArchivFehler::FORMAT; return; }
      if (archivLiesU16(puf + 4) != ARCHIV_VERSION) { fehl = ArchivFehler::VERSION; return; }
      dateienRest = archivLiesU16(puf + 6);
      summeRest   = archivLiesU32(puf + 8);
      if (!ziel->kopf(archivLiesU16(puf + 12), dateienRest, summeRest)) { fehl = ArchivFehler::ZIEL; return; }
      naechsteDatei();
    } else if (zustand == EINTRAG) {
      char name[ARCHIV_NAME];
      memcpy(name, puf, ARCHIV_NAME);
      if (name[ARCHIV_NAME - 1] != '\0' || !archivNameOk(name)) { fehl = ArchivFehler::NAME; return; }
      rest = archivLiesU32(puf + ARCHIV_NAME);
      if (rest > summeRest) { fehl = ArchivFehler::LAENGE; return; }
      summeRest -= rest;
      if (!ziel->beginn(name, rest)) { fehl = ArchivFehler::ZIEL; return; }
      crc = CRC32_START;
      zustand = rest ? DATEN : CRC;
    } else {                                                  // CRC
      if ((crc ^ CRC32_START) != archivLiesU32(puf)) { fehl = ArchivFehler::PRUEFSUMME; return; }
      if (!ziel->ende()) { fehl = ArchivFehler::ZIEL; return; }
      dateienRest--;
      naechsteDatei();
    }
  }

  void naechsteDatei() {
    if (dateienRest) { zustand = EINTRAG; return; }
    if (summeRest) { fehl = ArchivFehler::LAENGE; return; }   // Kopf verspricht mehr Daten
    zustand = FERTIG;
  }

  ArchivZiel  *ziel = nullptr;
  Zustand      zustand = KOPF;
  ArchivFehler fehl = ArchivFehler::KEINER;
  uint8_t      puf[ARCHIV_EINTRAG];
  size_t       pufN = 0;
  uint32_t     rest = 0, summeRest = 0, crc = 0;
  uint16_t     dateienRest = 0;
};
