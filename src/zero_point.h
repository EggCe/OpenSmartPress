/*
 * zero_point.h - History of the zero point (reading at rest) for judging drift and noise
 *
 * Between presses the load cell is unloaded. Every raw value taken at rest (drive idle, no job, SETTLE_MS
 * after the last movement) goes into the current section of SECTION_MS. At the end of a section, mean,
 * scatter and evaluated rest time go into a ring of N entries (240 x 2 min = 8 h). This gives a zero-point
 * history even in production with a press every few seconds: drift (temperature, creep after load) and
 * noise at rest.
 *
 * Raw counts without tare are stored; the reader converts to N with the current tare and factor (a new tare
 * then shifts the whole history equally). Integer sums around the first value of the section
 * (|deviation| <= DEV_MAX) keep it cheap even at 30000 SPS: n <= 3.6 million values,
 * deviation^2 <= 2^38 -> sum of squares < 2^60.
 *
 * No Arduino dependency, so that tests/host can check it on a PC.
 */
#pragma once

#include <math.h>
#include <stdint.h>

struct ZeroEntry {
  uint32_t tMs;          // end of the section (millis)
  float    mean;       // raw counts (without tare)
  uint16_t sigma100;     // scatter of the single values in 0.01 counts (saturated at 655.35)
  uint16_t quietDs;       // evaluated rest time in 0.1 s
};
static_assert(sizeof(ZeroEntry) == 12, "ZeroEntry must be 12 bytes");

class ZeroHistory {
 public:
  static constexpr uint16_t N            = 240;
  static constexpr uint32_t SECTION_MS = 120000;   // 2 min per entry
  static constexpr uint32_t SETTLE_MS = 1000;     // do not evaluate for this long after a movement
  static constexpr uint32_t MIN_QUIET_MS   = 2000;     // less rest in the section -> no entry
  static constexpr uint32_t GAP_MS    = 200;      // a larger gap between rest values does not count as rest time
  static constexpr int32_t  DEV_MAX      = 1L << 19; // larger deviation from the first value: discarded (load applied)

  void reset() {
    head_ = 0;
    n_ = 0;
    started_ = false;
    newSection(0);
  }

  // One raw value; tMs = millis(), quiet = drive idle and no job running
  void sample(int32_t counts, uint32_t tMs, bool quiet) {
    if (!started_) {
      started_ = true;
      newSection(tMs);
      disturbedMs_ = tMs;                       // let it settle after power-on as well
    }
    if (tMs - start_ >= SECTION_MS) {
      closeSection(tMs);
      // realign after a long pause (no samples), otherwise continue without gaps
      start_ = (tMs - start_ >= 2 * SECTION_MS) ? tMs : start_ + SECTION_MS;
    }
    if (!quiet) { disturbedMs_ = tMs; hasLast_ = false; return; }
    if (tMs - disturbedMs_ < SETTLE_MS) return;
    if (sectionN_ == 0) ref_ = counts;
    const int32_t d = counts - ref_;
    if (d > DEV_MAX || d < -DEV_MAX) { hasLast_ = false; return; }
    sectionN_++;
    s1_ += d;
    s2_ += (int64_t)d * d;
    if (hasLast_ && tMs - lastMs_ <= GAP_MS) quietMs_ += tMs - lastMs_;
    lastMs_ = tMs;
    hasLast_ = true;
  }

  uint16_t count() const { return n_; }
  // i = 0: oldest entry
  const ZeroEntry &entry(uint16_t i) const { return ring_[(uint16_t)((head_ + N - n_ + i) % N)]; }

 private:
  void newSection(uint32_t tMs) {
    start_ = tMs;
    sectionN_ = 0;
    s1_ = 0;
    s2_ = 0;
    quietMs_ = 0;
    hasLast_ = false;
  }

  void closeSection(uint32_t tMs) {
    if (sectionN_ >= 2 && quietMs_ >= MIN_QUIET_MS) {
      const double n = (double)sectionN_;
      const double m = (double)s1_ / n;
      double var = ((double)s2_ - (double)s1_ * m) / (n - 1.0);
      if (var < 0.0) var = 0.0;
      const double sig = sqrt(var) * 100.0;
      ZeroEntry &e = ring_[head_];
      e.tMs      = tMs;
      e.mean   = (float)((double)ref_ + m);
      e.sigma100 = (uint16_t)(sig > 65535.0 ? 65535.0 : sig + 0.5);
      const uint32_t ds = (quietMs_ + 50) / 100;
      e.quietDs   = (uint16_t)(ds > 65535u ? 65535u : ds);
      head_ = (uint16_t)((head_ + 1) % N);
      if (n_ < N) n_++;
    }
    const uint32_t s = start_;
    newSection(tMs);
    start_ = s;                              // sample() sets the new start
  }

  ZeroEntry ring_[N];
  uint16_t head_ = 0, n_ = 0;
  bool     started_ = false;
  uint32_t start_ = 0;          // start of the current section
  uint32_t disturbedMs_ = 0;       // last movement
  uint32_t lastMs_ = 0;      // last evaluated rest value
  bool     hasLast_ = false;
  int32_t  ref_ = 0;
  uint32_t sectionN_ = 0;
  int64_t  s1_ = 0, s2_ = 0;
  uint32_t quietMs_ = 0;
};
