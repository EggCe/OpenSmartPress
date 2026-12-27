/*
 * LastFilter.h - Short (4 values) and slow (approx. 32 values) mean of the load for force monitoring
 *
 * The load above tare is filtered. When tare or sign change, the filter values must be converted to the new
 * reference (changeReference): otherwise a contact search right after a new tare compares values with the old
 * and the new zero point - contact in the air, or too late by the tare change.
 *
 * add() runs in the ADC interrupt (core 1): integers only, inline. No Arduino dependency (tests/host).
 */
#pragma once

#include <stdint.h>

struct LoadFilter {
  int32_t          buf[4] = {0, 0, 0, 0};
  uint8_t          index  = 0;
  int32_t          sum  = 0;
  volatile int32_t emaQ4  = 0;          // slow mean (x16), approx. 16 ms at 2000 SPS

  // New load; returns the mean over 4 values
  inline __attribute__((always_inline)) int32_t add(int32_t load) {
    sum += load - buf[index];
    buf[index] = load;
    index = (uint8_t)((index + 1) & 3);
    emaQ4 = emaQ4 + ((load * 16 - emaQ4) / 32);
    return sum / 4;
  }

  int32_t mean() const { return sum / 4; }
  int32_t slow() const { return emaQ4 >> 4; }

  // Set all filter values to one load
  void set(int32_t load) {
    for (int32_t &p : buf) p = load;
    sum = 4 * load;
    emaQ4 = 16 * load;
  }

  // Load = (raw value - tare) * sign: convert the filter values to a new tare / new sign
  // (only with the ADC interrupt disabled)
  void changeReference(int32_t tareOld, int32_t signOld, int32_t tareNew, int32_t signNew) {
    sum = 0;
    for (int32_t &p : buf) { p = (p * signOld + tareOld - tareNew) * signNew; sum += p; }
    emaQ4 = (emaQ4 * signOld + 16 * (tareOld - tareNew)) * signNew;
  }
};
