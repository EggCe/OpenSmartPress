/*
 * DieStopGuard.h - Detects the die stop while pressing with compliance compensation
 *
 * Once the press head sits on the die, only the frame gives: the force rises as steeply as the frame
 * stiffness (1 / compliance). The compensated target then recedes downwards exactly as fast as the motor
 * moves - the remaining travel no longer shrinks. Without die stop detection the move ends only at the
 * maximum force. Hence the force rise over a path window: 0.08 mm, 70 % of the frame stiffness, within
 * 0.5 mm before the target. This tells the stop from stick-slip while seating (checked on 45 recorded rounds,
 * tests/host).
 * Do not shorten the window: an additional 0.02 mm window (3.3 N at 3 um/N) took the normal force ripple of
 * 2-4 N for the stop and ended all 47 presses of a session 0.02-0.09 mm before the target (2026-12-30).
 *
 * check() runs in the ADC interrupt (core 1): integers only, everything inline. No Arduino dependency,
 * so that tests/host can check it on a PC.
 */
#pragma once

#include <math.h>
#include <stdint.h>

struct DieStopGuard {
  static constexpr int32_t N = 256;     // ring size in steps (power of two, > every window)

  struct Limit {
    int32_t window = 0;                // force rise over this many steps ...
    int32_t counts  = 0;                // ... of at least this many counts (0 = check off)
    int32_t range = 0;                // only within this many steps before the compensated target
  };

  // Limits from compliance (steps per count) and steps/mm (core 0)
  static Limit limit(double stepsPerCount, double stepsPerMm, double windowMm, double fraction,
                       double rangeMm, int32_t windowMax) {
    Limit g;
    int32_t w = (int32_t)lround(windowMm * stepsPerMm);
    if (w < 2) w = 2;
    if (w > windowMax) w = windowMax;
    g.window = w;
    g.counts  = (int32_t)lround(fraction * (double)w / stepsPerCount);
    g.range = (int32_t)lround(rangeMm * stepsPerMm);
    return g;
  }
  static Limit limitLong(double stepsPerCount, double stepsPerMm) {
    return limit(stepsPerCount, stepsPerMm, 0.08, 0.7, 0.5, N - 8);
  }

  int32_t load[N];                      // load when the position was reached
  int32_t pos    = 0;                   // last position entered
  int32_t count = 0;                   // positions entered since start()

  void start(int32_t position) { pos = position; count = 0; }

  // New sample: position p, load m, remaining travel to the compensated target. true = die stop detected
  inline __attribute__((always_inline)) bool check(int32_t p, int32_t m, int32_t remaining, const Limit &longLimit) {
    if (p > pos) {                      // new position(s): enter the load
      int32_t q = pos;
      if (p - q > N) q = p - N;
      while (q < p) { q++; load[q & (N - 1)] = m; }
      count += p - pos;
      pos = p;
    }
    return steep(p, m, remaining, longLimit);
  }

 private:
  inline __attribute__((always_inline)) bool steep(int32_t p, int32_t m, int32_t remaining, const Limit &g) const {
    return g.counts > 0 && remaining <= g.range && count > g.window &&
           m - load[(p - g.window) & (N - 1)] >= g.counts;
  }
};
