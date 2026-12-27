/*
 * rahmen.h - USB binary frame (mode 'm 4'), 8 bytes per sample
 *
 *   A5 5A | seq u16 LE | counts i24 LE | CRC-8 (polynomial 0x07, initial 0) over bytes 2..6
 *
 * The format is described in the README (data formats) - change both together.
 * No Arduino dependency, so that tests/host can check it on a PC.
 */
#pragma once

#include <stdint.h>
#include "pruefsumme.h"

constexpr uint8_t FRAME_LENGTH = 8;

// crc8Init() must have run before
inline void binaryFrame(uint8_t f[FRAME_LENGTH], uint32_t seq, int32_t counts) {
  const uint32_t c = (uint32_t)counts;
  f[0] = 0xA5;
  f[1] = 0x5A;
  f[2] = (uint8_t)(seq);
  f[3] = (uint8_t)(seq >> 8);
  f[4] = (uint8_t)(c);
  f[5] = (uint8_t)(c >> 8);
  f[6] = (uint8_t)(c >> 16);
  f[7] = crc8(&f[2], 5);
}
