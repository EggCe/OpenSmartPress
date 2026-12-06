/*
 * version.h – Firmware-Version
 *
 * Die CI schreibt bei einem Release-Tag (v*) die Datei fw_version.h ins Sketch-Verzeichnis
 * (#define FW_VERSION "v1.2.0", git-ignoriert). Ohne sie gilt "dev" – lokal übersetzt.
 * FW_DATUM ist das Übersetzungsdatum (ohne Leerzeichen, damit es in "#CFG k=v" passt).
 */
#pragma once

#if __has_include("../fw_version.h")
#include "../fw_version.h"
#endif

#ifndef FW_VERSION
#define FW_VERSION "dev"
#endif

// __DATE__ = "Mmm dd yyyy" → "yyyy-mm-dd"
namespace fwdatum {
constexpr int monat(const char *d) {
  return d[0] == 'J' ? (d[1] == 'a' ? 1 : (d[2] == 'n' ? 6 : 7))
       : d[0] == 'F' ? 2
       : d[0] == 'M' ? (d[2] == 'r' ? 3 : 5)
       : d[0] == 'A' ? (d[1] == 'p' ? 4 : 8)
       : d[0] == 'S' ? 9
       : d[0] == 'O' ? 10
       : d[0] == 'N' ? 11 : 12;
}
struct Text { char z[11]; };
constexpr Text bauen(const char *d) {
  return Text{{d[7], d[8], d[9], d[10], '-', (char)('0' + monat(d) / 10), (char)('0' + monat(d) % 10), '-',
               d[4] == ' ' ? '0' : d[4], d[5], '\0'}};
}
}  // namespace fwdatum

inline const char *fwDatum() {
  static constexpr fwdatum::Text t = fwdatum::bauen(__DATE__);
  return t.z;
}
