/*
 * welford.h - Mean and variance according to Welford (numerically stable)
 *
 * No Arduino dependency, so that tests/host can check it on a PC.
 */
#pragma once

#include <math.h>
#include <stdint.h>

struct Welford {
  uint32_t n;
  double   mean;
  double   m2;
  void reset() { n = 0; mean = 0.0; m2 = 0.0; }
  void add(double x) {
    n++;
    double d = x - mean;
    mean += d / (double)n;
    m2 += d * (x - mean);
  }
  double stdDev() const { return (n > 1) ? sqrt(m2 / (double)(n - 1)) : 0.0; }
};
