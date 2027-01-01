/*
 * DieStopGuard.h - Detects the die stop while pressing with compliance compensation
 *
 * Once the press head sits on the die, only the frame gives: the force rises as steeply as the frame
 * stiffness (1 / compliance). The compensated target then recedes downwards exactly as fast as the motor
 * moves - the remaining travel no longer shrinks. Without die stop detection the move ends only at the
 * maximum force. Hence the force rise over a path window: 0.08 mm, 70 % of the frame stiffness, within
 * 0.5 mm before the target. This tells the stop from stick-slip while seating (checked on 45 recorded rounds,
 * tests/host).
 *
 * Touching the stop is not enough: with only 1-4 N (session 2026-12-30, 0.02 mm window) or 16-24 N (2027-01-01)
 * on the stop the cartridges could still be pushed down by hand, with 100-128 N they could not. seat() therefore
 * goes on by an adjustable force after the detection ('mp stopforce'). If the force stops rising steeply meanwhile,
 * the bullet had only been stuck: the search for the stop goes on.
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

  bool    pushing = false;              // stop detected, pressing on to 'goal'
  int32_t goal   = 0;                   // load at which the press-on force is reached

  void start(int32_t position) { pos = position; count = 0; pushing = false; }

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

  // Seating: true = die stop detected and the load has risen by another 'extra' counts (0 = halt at the detection)
  inline __attribute__((always_inline)) bool seat(int32_t p, int32_t m, int32_t remaining, const Limit &g, int32_t extra) {
    const bool hit = check(p, m, remaining, g);
    if (!pushing) {
      if (!hit) return false;
      if (extra <= 0) return true;
      goal = m + extra;
      pushing = true;
      return false;
    }
    if (m >= goal) return true;
    if (m - load[(p - g.window) & (N - 1)] < g.counts / 2) pushing = false;
    return false;
  }

 private:
  inline __attribute__((always_inline)) bool steep(int32_t p, int32_t m, int32_t remaining, const Limit &g) const {
    return g.counts > 0 && remaining <= g.range && count > g.window &&
           m - load[(p - g.window) & (N - 1)] >= g.counts;
  }
};
