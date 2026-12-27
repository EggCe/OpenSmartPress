/*
 * SensorWaechter.h - Detects a sensor fault from the raw value of the ADS1256
 *
 * A broken wire, missing bridge excitation or a disturbed SPI line show up as
 *   a) clipping: the value is at the positive or negative limit, or
 *   b) a frozen value: SAME_MAX equal raw values in a row. With 24 bits and the
 *      inherent noise of the measuring chain this practically never happens in use.
 * In both cases the load is unknown - a downward move must not continue, because the
 * maximum force would never be detected (e.g. negative limit with a broken wire).
 *
 * Runs in the ADC interrupt (core 1): integers only, everything inline. No Arduino
 * dependency, so that tests/ can check it on a PC.
 */
#pragma once

#include <stdint.h>

struct SensorGuard {
  enum Kind : uint8_t { OK = 0, CLIPPED = 1, FROZEN = 2 };

  // Like ADS1256::isClipped(): approx. 0.1 % distance to full scale (adc.cpp checks that they are equal)
  static constexpr int32_t  CLIP_LIMIT = 0x7FFFFF - 8388;
  static constexpr uint16_t SAME_MAX  = 64;   // 32 ms at 2000 SPS, approx. 2 ms at 30000 SPS

  int32_t  last = 0;
  uint16_t same  = 0;      // this many values equal to the previous one
  uint8_t  kind     = OK;

  // Check a new raw value. Returns the current fault state (Kind), OK = sensor plausible.
  inline __attribute__((always_inline)) uint8_t check(int32_t raw) {
    if (raw == last) {
      if (same < SAME_MAX) same++;
    } else {
      same = 0;
      last = raw;
    }
    if (raw >= CLIP_LIMIT || raw <= -CLIP_LIMIT) kind = CLIPPED;
    else if (same >= SAME_MAX)                 kind = FROZEN;
    else                                           kind = OK;
    return kind;
  }

  void reset() { last = 0; same = 0; kind = OK; }
};
