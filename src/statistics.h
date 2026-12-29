/*
 * statistics.h - Running statistics over raw values (Welford) and result of a noise measurement
 */
#pragma once

#include <Arduino.h>
#include <math.h>
#include "welford.h"
#include "drivers/ADS1256.h"

// Statistics over raw values: Welford, block means (10 SPS equivalent), gaps
struct Statistics {
  Welford  raw;
  Welford  block;           // means over blockLength raw values each
  int32_t  minimum;
  int32_t  maximum;
  uint32_t blockLength;     // 0 = no block averaging
  uint32_t blockCounter;
  int64_t  blockSum;
  uint32_t seqFirst, seqLast;
  uint32_t tFirst, tLast;

  void reset(uint32_t blockLen) {
    raw.reset(); block.reset();
    minimum = INT32_MAX; maximum = INT32_MIN;
    blockLength = blockLen; blockCounter = 0; blockSum = 0;
    seqFirst = seqLast = tFirst = tLast = 0;
  }
  void add(const ADS1256::Sample &m) {
    if (raw.n == 0) { seqFirst = m.seq; tFirst = m.tMicros; }
    seqLast = m.seq; tLast = m.tMicros;
    raw.add((double)m.counts);
    if (m.counts < minimum) minimum = m.counts;
    if (m.counts > maximum) maximum = m.counts;
    if (blockLength > 0) {
      blockSum += m.counts;
      if (++blockCounter >= blockLength) {
        block.add((double)blockSum / (double)blockLength);
        blockSum = 0;
        blockCounter = 0;
      }
    }
  }
  uint32_t expected() const { return raw.n ? (seqLast - seqFirst + 1) : 0; }
  uint32_t lost() const { return expected() - raw.n; }
  // actual data rate from timestamps and sequence number
  double rateActual() const {
    uint32_t dt = tLast - tFirst;
    return (dt > 0 && seqLast != seqFirst) ? (double)(seqLast - seqFirst) * 1e6 / (double)dt : 0.0;
  }
};

// Result of a noise measurement
struct NoiseResult {
  float    sps;
  uint32_t n;
  uint32_t lost;
  double   rateActual;
  double   mean;      // Counts
  double   sigma;       // Counts
  int32_t  minimum, maximum;
  double   sigma10;     // counts, scatter of the 10 SPS block means (0 = not available)
  uint32_t blocks;
  bool     clip;
};

// Result from statistics at the current data rate
NoiseResult noiseResult(const Statistics &s, bool clip);
