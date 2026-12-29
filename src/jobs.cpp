#include "jobs.h"

#include <math.h>
#include "config.h"
#include "message.h"
#include "settings.h"
#include "adc.h"
#include "filter.h"
#include "motor.h"
#include "usb_output.h"
#include "processing.h"
#include "web/wifi_manager.h"

static constexpr uint32_t N_MAX = 2000000UL;

const float COMPARE_DEFAULT[8] = {100, 500, 1000, 2000, 3750, 7500, 15000, 30000};

// Job (tare, calibration, noise analysis)
static Job   job = JOB_NONE;
static uint32_t  jobN = 0;
static uint32_t  discardJob = 0;    // skip settling values at the start
static float     jobWeightG = 0.0f;
static bool      jobClip = false;
static Statistics stat;

// Noise comparison across several data rates
static bool           compareActive = false;
static bool           compareNext = false;   // next step due in loop()
static float          compareRates[COMPARE_MAX];
static NoiseResult compareResults[COMPARE_MAX];
static uint8_t        compareCount = 0;
static uint8_t        compareIndex = 0;
static float          compareSeconds = 3.0f;
static uint8_t        compareStartCode = ADS1256::DR_100;
static uint8_t        compareDone = 0;        // rates in the last complete comparison
static uint32_t       compareTimeMs = 0;

// Last noise analysis
static NoiseResult noiseLast;
static uint32_t       noiseTimeMs = 0;
static bool           noisePresent = false;

static void printNoise(const NoiseResult &e);
static void printNoiseLine(const NoiseResult &e);
static void printCompareTable();
static void compareFinish(bool aborted);

// ===========================================================================
// Jobs
// ===========================================================================
bool jobRunning() {
  return job != JOB_NONE || compareActive;
}

void startJob(Job a, uint32_t n, uint32_t discard) {
  if (n < 2) n = 2;
  if (n > N_MAX) n = N_MAX;
  float sps = ads.sampleRate();
  stat.reset(blockLength10());
  job = a;
  jobN = n;
  discardJob = discard;
  jobClip = false;
  ads.flush();                     // only evaluate values from now on
  sampleTimeoutRestart();
  if (a == JOB_COMPARE) {
    msg.printf("# Noise comparison %u/%u: %.1f SPS, %lu samples (approx. %.1f s) ...\n",
                compareIndex + 1, compareCount, sps, (unsigned long)n, (double)n / sps);
    return;
  }
  const char *name = (a == JOB_TARE) ? "Tare" : (a == JOB_CALIBRATE) ? "Calibration" : "Noise analysis";
  msg.printf("# %s: recording %lu samples (approx. %.1f s), abort with 'x' ...\n",
              name, (unsigned long)n, (double)n / sps);
}

void startCalibration(float weightG, uint32_t n) {
  jobWeightG = weightG;
  startJob(JOB_CALIBRATE, n);
}

void abortJob(const char *reason) {
  if (!jobRunning()) return;
  job = JOB_NONE;
  msg.printf("# Job aborted: %s\n", reason);
  if (compareActive) compareFinish(true);
}

void jobClipped() {
  jobClip = true;
}

NoiseResult noiseResult(const Statistics &s, bool clip) {
  NoiseResult e;
  e.sps      = ads.sampleRate();
  e.n        = s.raw.n;
  e.lost = s.lost();
  e.rateActual  = s.rateActual();
  e.mean   = s.raw.mean;
  e.sigma    = s.raw.stdDev();
  e.minimum  = s.minimum;
  e.maximum  = s.maximum;
  e.blocks  = s.block.n;
  e.sigma10  = (s.block.n >= 5) ? s.block.stdDev() : 0.0;
  e.clip     = clip;
  return e;
}

static void finishJob() {
  Job a = job;
  job = JOB_NONE;

  const double uvPerCount = ads.microvoltsPerCount();
  const double sigma = stat.raw.stdDev();
  uint32_t lost = stat.lost();

  if (jobClip) {
    msg.println(F("# WARNING: the ADC was clipped during the recording - result unusable!"));
  }
  if (lost > 0 && a != JOB_COMPARE) {
    msg.printf("# Note: %lu samples were lost during the recording.\n", (unsigned long)lost);
  }

  if (a == JOB_TARE) {
    if (jobClip) { msg.println(F("# Tare NOT applied.")); return; }
    cfg.tare = stat.raw.mean;
    driveSend(drive::CommandType::PARAM, 0);   // force monitoring and load display use the new tare immediately
    msg.printf("# Tare set: %.1f counts (%.3f uV bridge offset), standard deviation %.2f counts\n",
                cfg.tare, cfg.tare * uvPerCount, sigma);
    msg.println(F("# Save permanently with 's'."));
    sendCfg();
    return;
  }

  if (a == JOB_CALIBRATE) {
    double delta = stat.raw.mean - cfg.tare;
    // Uncertainty of the MEAN (not of a single value!). Estimated from the 0.1 s block means
    // so that slow noise and drift are included; otherwise from the raw scatter.
    const double sem = (stat.block.n >= 5) ? stat.block.stdDev() / sqrt((double)stat.block.n)
                                           : sigma / sqrt((double)stat.raw.n);
    const double semDiff = sem * M_SQRT2;          // tare and calibration each have their own uncertainty
    double minimumDelta = 10.0 * semDiff;
    if (minimumDelta < 20.0) minimumDelta = 20.0;            // absolute lower limit (approx. 2 g at 10 counts/g)
    if (jobClip || fabs(delta) < minimumDelta) {
      msg.printf("# ERROR: signal change too small or invalid (%.1f counts, at least %.1f counts needed; "
                  "uncertainty of the mean %.2f counts).\n", delta, minimumDelta, sem);
      msg.println(F("# Is the weight on the scale? Was it tared without load before? Factor NOT changed."));
      return;
    }
    cfg.factor = (float)(delta / (double)jobWeightG);   // the sign is kept
    cfg.calibrated = 1;
    driveSend(drive::CommandType::PARAM, 0);
    // Plausibility: cell sensitivity in mV/V calculated from it
    double sensitivity = fabs((double)cfg.factor) * RATED_LOAD_G * uvPerCount / 1000.0 / EXCITATION_V;
    msg.printf("# Calibrated with %.2f g: change %.1f counts (%.3f uV)\n",
                jobWeightG, delta, delta * uvPerCount);
    msg.printf("# Calibration factor: %.5f counts/g%s\n", cfg.factor,
                cfg.factor < 0 ? "  (negative: signal polarity is reversed, handled automatically)" : "");
    const double relUncertainty = 100.0 * semDiff / fabs(delta);
    msg.printf("# Statistical uncertainty of the factor: +-%.3f %% (= +-%.1f g at %.0f kg)\n",
                relUncertainty, relUncertainty / 100.0 * RATED_LOAD_G, RATED_LOAD_G / 1000.0);
    if (jobWeightG < 0.05f * RATED_LOAD_G) {
      msg.printf("# Note: the calibration weight is small (%.0f g < 5 %% of the rated load). Errors in the factor grow\n"
                  "#       up to the rated load. For best accuracy use at least %.0f kg (10 %%).\n",
                  jobWeightG, RATED_LOAD_G * 0.1 / 1000.0);
    }
    msg.printf("# Corresponds to a sensitivity of %.3f mV/V at %.0f kg", sensitivity, RATED_LOAD_G / 1000.0);
    msg.println((sensitivity < 0.8 || sensitivity > 2.4) ? F("  -> OUTSIDE the expected range 1.0-2.0 mV/V, please check!")
                                            : F("  -> plausible"));
    msg.println(F("# Save permanently with 's'."));
    sendCfg();
    return;
  }

  NoiseResult e = noiseResult(stat, jobClip);
  if (a == JOB_NOISE) {
    noiseLast = e;
    noiseTimeMs = millis();
    noisePresent = true;
    printNoise(e);
    printNoiseLine(e);
    return;
  }

  // ----- one step of the noise comparison -----
  if (compareIndex < COMPARE_MAX) compareResults[compareIndex] = e;
  printNoiseLine(e);
  compareIndex++;
  compareNext = true;          // change the rate only in loop(), not in the middle of processing
}

bool jobSample(const ADS1256::Sample &m) {
  if (job == JOB_NONE) return false;
  if (discardJob > 0) {
    discardJob--;            // settling after a rate change
  } else {
    stat.add(m);
    if (stat.raw.n >= jobN) finishJob();
  }
  return true;
}

// ===========================================================================
// Noise analysis: output
// ===========================================================================
static void printNoise(const NoiseResult &e) {
  const double uv = ads.microvoltsPerCount();
  const double absFactor = fabs((double)cfg.factor);
  const double ss = (double)e.maximum - (double)e.minimum;
  const char *uncalNote = cfg.calibrated ? "" : "  (g not calibrated!)";

  msg.println(F("# ================= Noise analysis ================="));
  msg.printf("# Samples:            %lu at %.1f SPS (measured %.2f SPS), PGA %u, unfiltered\n",
              (unsigned long)e.n, e.sps, e.rateActual, ads.gain());
  msg.printf("# Lost samples:       %lu\n", (unsigned long)e.lost);
  msg.printf("# Mean:               %.2f counts = %.3f uV = %.2f g\n",
              e.mean, e.mean * uv, toGrams(e.mean));
  msg.printf("# Standard deviation: %.3f counts = %.4f uV = %.4f g%s\n",
              e.sigma, e.sigma * uv, e.sigma / absFactor, uncalNote);
  msg.printf("# Minimum:            %ld counts = %.3f uV\n", (long)e.minimum, e.minimum * uv);
  msg.printf("# Maximum:            %ld counts = %.3f uV\n", (long)e.maximum, e.maximum * uv);
  msg.printf("# Peak to peak:       %.0f counts = %.4f uV = %.4f g\n", ss, ss * uv, ss / absFactor);
  if (e.sigma > 0.0) {
    // relative to the full ADC range of 2^24 counts (+-2*Vref/PGA)
    msg.printf("# Effective resolution:   %.2f bits (RMS, relative to the ADC full scale)\n",
                log2(16777216.0 / e.sigma));
    msg.printf("# Noise-free resolution:  %.2f bits (6.6 sigma)\n", log2(16777216.0 / (6.6 * e.sigma)));
    double parts = (double)RATED_LOAD_G * absFactor / e.sigma;
    msg.printf("# Relative to %.0f kg:     %.0f divisions (1 sigma) = %.2f bits\n",
                RATED_LOAD_G / 1000.0, parts, log2(parts));
  } else {
    msg.println(F("# Effective resolution:   24 bits (no noise measurable - check the signal!)"));
  }
  if (e.sigma10 > 0.0) {
    // Measured scatter of the means over 0.1 s each: shows what a high
    // data rate + averaging gains compared with a low data rate.
    msg.printf("# Averaged to 10 SPS (%lu blocks): %.4f counts = %.5f uV = %.5f g = %.2f bits\n",
                (unsigned long)e.blocks, e.sigma10, e.sigma10 * uv, e.sigma10 / absFactor,
                log2(16777216.0 / e.sigma10));
  } else if (e.sps >= 20.0f) {
    msg.println(F("# Averaged to 10 SPS: too few blocks (at least 5, so measure >= 0.5 s)"));
  }
  msg.println(F("# ================================================="));
}

// Machine-readable line (#NOISE, for evaluation on the serial port)
static void printNoiseLine(const NoiseResult &e) {
  const double uv = ads.microvoltsPerCount();
  const double absFactor = fabs((double)cfg.factor);
  double enob = e.sigma > 0.0 ? log2(16777216.0 / e.sigma) : 24.0;
  double nfb  = e.sigma > 0.0 ? log2(16777216.0 / (6.6 * e.sigma)) : 24.0;
  msg.printf("#NOISE rate=%g rate_actual=%.3f rate_name=%g n=%lu lost=%lu mean=%.3f sigma=%.5f "
              "sigma_uv=%.6f sigma_g=%.6f enob=%.3f nfbit=%.3f sigma10=%.5f sigma10_g=%.6f pp=%ld clip=%u\n",
              e.sps, e.rateActual, roundf(e.sps / ads.clockFactor() * 10.0f) / 10.0f, (unsigned long)e.n, (unsigned long)e.lost, e.mean, e.sigma,
              e.sigma * uv, e.sigma / absFactor, enob, nfb, e.sigma10, e.sigma10 / absFactor,
              (long)(e.maximum - e.minimum), e.clip ? 1 : 0);
}

static void printCompareTable() {
  const double uv = ads.microvoltsPerCount();
  const double absFactor = fabs((double)cfg.factor);
  msg.println(F("# ============================== Noise comparison =============================="));
  msg.printf("# PGA %u, 1 count = %.4f nV, factor %.4f counts/g%s, Wi-Fi %s\n", ads.gain(), uv * 1000.0,
              cfg.factor, cfg.calibrated ? "" : " (not calibrated)", wifiOn ? "on" : "off");
  msg.println(F("#     SPS |       n |  lost | sigma cnt | sigma uV | sigma g  | ENOB  | NF bit | sigma g @10SPS"));
  for (uint8_t i = 0; i < compareIndex && i < COMPARE_MAX; i++) {
    const NoiseResult &e = compareResults[i];
    double enob = e.sigma > 0.0 ? log2(16777216.0 / e.sigma) : 24.0;
    double nfb  = e.sigma > 0.0 ? log2(16777216.0 / (6.6 * e.sigma)) : 24.0;
    char s10[16];
    if (e.sigma10 > 0.0) snprintf(s10, sizeof(s10), "%.5f", e.sigma10 / absFactor);
    else                 snprintf(s10, sizeof(s10), "-");
    msg.printf("# %7.1f | %7lu | %5lu | %9.3f | %8.4f | %8.4f | %5.2f | %6.2f | %s%s\n",
                e.sps, (unsigned long)e.n, (unsigned long)e.lost, e.sigma, e.sigma * uv,
                e.sigma / absFactor, enob, nfb, s10, e.clip ? "  CLIPPED" : "");
  }
  msg.println(F("# ENOB = log2(2^24 / sigma), NF bit = noise-free (6.6 sigma)."));
  msg.println(F("# sigma @10SPS = measured deviation of the 0.1 s means (comparable across all rates)."));
  msg.println(F("# ============================================================================="));
}

// ===========================================================================
// Noise comparison across several data rates
// ===========================================================================
bool lastNoiseAnalysis(NoiseResult &e, uint32_t &timeMs) {
  if (!noisePresent) return false;
  e = noiseLast;
  timeMs = noiseTimeMs;
  return true;
}

uint8_t lastNoiseCompare(const NoiseResult *&e, uint32_t &timeMs) {
  e = compareResults;
  timeMs = compareTimeMs;
  return compareDone;
}

void startCompare(float seconds, const float *rates, uint8_t count) {
  compareSeconds  = seconds;
  compareCount    = count;
  compareIndex     = 0;
  compareDone    = 0;              // compareResults is overwritten now
  compareStartCode = cfg.drateCode;
  for (uint8_t i = 0; i < count; i++) compareRates[i] = rates[i];
  compareActive  = true;
  compareNext = true;          // first step in loop()
  msg.printf("# Noise comparison: %u data rates, %.1f s each. Leave the cell unloaded and still! Abort with 'x'.\n",
              count, seconds);
}

bool compareDue() {
  return compareNext;
}

void compareStep() {
  compareNext = false;
  if (!compareActive) return;
  if (compareIndex >= compareCount) { compareFinish(false); return; }

  uint8_t code = 0;
  ADS1256::codeFromRate(compareRates[compareIndex], code);
  if (!setRate(code, false)) {
    abortJob("data rate could not be set");
    return;
  }
  float sps = ads.sampleRate();
  uint32_t n = (uint32_t)lroundf(sps * compareSeconds);
  if (n < 50) n = 50;
  // Settling after the rate change: discard approx. 50 ms or at least 3 values
  uint32_t discard = (uint32_t)lroundf(sps * 0.05f);
  if (discard < 3) discard = 3;
  startJob(JOB_COMPARE, n, discard);
}

static void compareFinish(bool aborted) {
  compareActive = false;
  compareNext = false;
  if (compareIndex > 0) printCompareTable();
  if (aborted) {
    msg.println(F("# Noise comparison aborted."));
  } else {
    compareDone = (uint8_t)min<uint32_t>(compareIndex, COMPARE_MAX);
    compareTimeMs = millis();
  }
  // Restore the original data rate
  if (cfg.drateCode != compareStartCode) {
    setRate(compareStartCode, true);
  }
}
