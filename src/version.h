/*
 * version.h – Firmware version
 *
 * For a release tag (v*) the CI writes the file fw_version.h into the sketch folder
 * (#define FW_VERSION "v1.2.0", git-ignored). Without it "dev" applies – built locally.
 * fwDate() is the build date (without spaces, so that it fits into "#CFG k=v").
 */
#pragma once

#if __has_include("../fw_version.h")
#include "../fw_version.h"
#endif

#ifndef FW_VERSION
#define FW_VERSION "dev"
#endif

// __DATE__ = "Mmm dd yyyy" → "yyyy-mm-dd"
namespace fwdate {
constexpr int month(const char *d) {
  return d[0] == 'J' ? (d[1] == 'a' ? 1 : (d[2] == 'n' ? 6 : 7))
       : d[0] == 'F' ? 2
       : d[0] == 'M' ? (d[2] == 'r' ? 3 : 5)
       : d[0] == 'A' ? (d[1] == 'p' ? 4 : 8)
       : d[0] == 'S' ? 9
       : d[0] == 'O' ? 10
       : d[0] == 'N' ? 11 : 12;
}
struct Text { char z[11]; };
constexpr Text build(const char *d) {
  return Text{{d[7], d[8], d[9], d[10], '-', (char)('0' + month(d) / 10), (char)('0' + month(d) % 10), '-',
               d[4] == ' ' ? '0' : d[4], d[5], '\0'}};
}
}  // namespace fwdate

inline const char *fwDate() {
  static constexpr fwdate::Text t = fwdate::build(__DATE__);
  return t.z;
}
