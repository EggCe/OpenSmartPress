/*
 * statistik.h - Laufende Statistik über Rohwerte (Welford) und Ergebnis einer Rauschmessung
 */
#pragma once

#include <Arduino.h>
#include <math.h>
#include "welford.h"
#include "treiber/ADS1256.h"

// Statistik über Rohwerte: Welford, Blockmittel (10-SPS-Äquivalent), Lücken
struct Statistics {
  Welford  raw;
  Welford  block;           // Mittelwerte über je blockLength Rohwerte
  int32_t  minimum;
  int32_t  maximum;
  uint32_t blockLength;     // 0 = keine Blockmittelung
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
  // tatsächliche Datenrate aus Zeitstempeln und laufender Nummer
  double rateActual() const {
    uint32_t dt = tLast - tFirst;
    return (dt > 0 && seqLast != seqFirst) ? (double)(seqLast - seqFirst) * 1e6 / (double)dt : 0.0;
  }
};

// Ergebnis einer Rauschmessung
struct NoiseResult {
  float    sps;
  uint32_t n;
  uint32_t lost;
  double   rateActual;
  double   mean;      // Counts
  double   sigma;       // Counts
  int32_t  minimum, maximum;
  double   sigma10;     // Counts, Streuung der 10-SPS-Blockmittel (0 = nicht verfügbar)
  uint32_t blocks;
  bool     clip;
};

// Ergebnis aus einer Statistik bei der aktuellen Datenrate
NoiseResult noiseResult(const Statistics &s, bool clip);
