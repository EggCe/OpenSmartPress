#include "auftraege.h"

#include <math.h>
#include "konfig.h"
#include "meldung.h"
#include "einstellungen.h"
#include "adc.h"
#include "filter.h"
#include "motor.h"
#include "usb_ausgabe.h"
#include "verarbeitung.h"
#include "web/wlan.h"

static constexpr uint32_t N_MAX = 2000000UL;

const float COMPARE_DEFAULT[8] = {100, 500, 1000, 2000, 3750, 7500, 15000, 30000};

// Auftrag (Tara, Kalibrierung, Rauschanalyse)
static Job   job = JOB_NONE;
static uint32_t  jobN = 0;
static uint32_t  discardJob = 0;    // Einschwingwerte am Anfang überspringen
static float     jobWeightG = 0.0f;
static bool      jobClip = false;
static Statistics stat;

// Rauschvergleich über mehrere Datenraten
static bool           compareActive = false;
static bool           compareNext = false;   // nächster Schritt in loop() fällig
static float          compareRates[COMPARE_MAX];
static NoiseResult compareResults[COMPARE_MAX];
static uint8_t        compareCount = 0;
static uint8_t        compareIndex = 0;
static float          compareSeconds = 3.0f;
static uint8_t        compareStartCode = ADS1256::DR_100;
static uint8_t        compareDone = 0;        // Raten im letzten vollständigen Vergleich
static uint32_t       compareTimeMs = 0;

// Letzte Rauschanalyse
static NoiseResult noiseLast;
static uint32_t       noiseTimeMs = 0;
static bool           noisePresent = false;

static void printNoise(const NoiseResult &e);
static void printNoiseLine(const NoiseResult &e);
static void printCompareTable();
static void compareFinish(bool aborted);

// ===========================================================================
// Aufträge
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
  ads.flush();                     // nur Werte ab jetzt auswerten
  sampleTimeoutRestart();
  if (a == JOB_COMPARE) {
    msg.printf("# Rauschvergleich %u/%u: %.1f SPS, %lu Messungen (ca. %.1f s) ...\n",
                compareIndex + 1, compareCount, sps, (unsigned long)n, (double)n / sps);
    return;
  }
  const char *name = (a == JOB_TARE) ? "Tara" : (a == JOB_CALIBRATE) ? "Kalibrierung" : "Rauschanalyse";
  msg.printf("# %s: nehme %lu Messungen auf (ca. %.1f s), Abbruch mit 'x' ...\n",
              name, (unsigned long)n, (double)n / sps);
}

void startCalibration(float weightG, uint32_t n) {
  jobWeightG = weightG;
  startJob(JOB_CALIBRATE, n);
}

void abortJob(const char *reason) {
  if (!jobRunning()) return;
  job = JOB_NONE;
  msg.printf("# Auftrag abgebrochen: %s\n", reason);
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
    msg.println(F("# WARNUNG: Waehrend der Aufnahme war der ADC uebersteuert - Ergebnis unbrauchbar!"));
  }
  if (lost > 0 && a != JOB_COMPARE) {
    msg.printf("# Hinweis: %lu Messwerte gingen waehrend der Aufnahme verloren.\n", (unsigned long)lost);
  }

  if (a == JOB_TARE) {
    if (jobClip) { msg.println(F("# Tara NICHT uebernommen.")); return; }
    cfg.tare = stat.raw.mean;
    driveSend(drive::CommandType::PARAM, 0);   // Kraftüberwachung und Lastanzeige sofort mit neuer Tara
    msg.printf("# Tara gesetzt: %.1f Counts (%.3f uV Brueckenoffset), Streuung %.2f Counts\n",
                cfg.tare, cfg.tare * uvPerCount, sigma);
    msg.println(F("# Mit 's' dauerhaft speichern."));
    sendCfg();
    return;
  }

  if (a == JOB_CALIBRATE) {
    double delta = stat.raw.mean - cfg.tare;
    // Unsicherheit des MITTELWERTS (nicht des Einzelwerts!). Aus den 0,1-s-Blockmitteln
    // geschätzt, damit langsames Rauschen und Drift mitzählen; sonst aus der Rohstreuung.
    const double sem = (stat.block.n >= 5) ? stat.block.stdDev() / sqrt((double)stat.block.n)
                                           : sigma / sqrt((double)stat.raw.n);
    const double semDiff = sem * M_SQRT2;          // Tara und Kalibrierung je mit eigener Unsicherheit
    double minimumDelta = 10.0 * semDiff;
    if (minimumDelta < 20.0) minimumDelta = 20.0;            // absolute Untergrenze (ca. 2 g bei 10 Counts/g)
    if (jobClip || fabs(delta) < minimumDelta) {
      msg.printf("# FEHLER: Signalaenderung zu klein oder ungueltig (%.1f Counts, noetig mind. %.1f Counts; "
                  "Unsicherheit des Mittelwerts %.2f Counts).\n", delta, minimumDelta, sem);
      msg.println(F("# Liegt das Gewicht auf? Wurde vorher ohne Last tariert? Faktor NICHT geaendert."));
      return;
    }
    cfg.factor = (float)(delta / (double)jobWeightG);   // Vorzeichen bleibt erhalten
    cfg.calibrated = 1;
    driveSend(drive::CommandType::PARAM, 0);
    // Plausibilität: daraus berechnete Empfindlichkeit der Zelle in mV/V
    double sensitivity = fabs((double)cfg.factor) * RATED_LOAD_G * uvPerCount / 1000.0 / EXCITATION_V;
    msg.printf("# Kalibriert mit %.2f g: Aenderung %.1f Counts (%.3f uV)\n",
                jobWeightG, delta, delta * uvPerCount);
    msg.printf("# Kalibrierfaktor: %.5f Counts/g%s\n", cfg.factor,
                cfg.factor < 0 ? "  (negativ: Signal ist verpolt, wird automatisch beruecksichtigt)" : "");
    const double relUncertainty = 100.0 * semDiff / fabs(delta);
    msg.printf("# Statistische Unsicherheit des Faktors: +-%.3f %% (= +-%.1f g bei %.0f kg)\n",
                relUncertainty, relUncertainty / 100.0 * RATED_LOAD_G, RATED_LOAD_G / 1000.0);
    if (jobWeightG < 0.05f * RATED_LOAD_G) {
      msg.printf("# Hinweis: Kalibriergewicht ist klein (%.0f g < 5 %% der Nennlast). Fehler im Faktor wachsen\n"
                  "#          bis zur Nennlast mit. Fuer beste Genauigkeit mind. %.0f kg (10 %%) verwenden.\n",
                  jobWeightG, RATED_LOAD_G * 0.1 / 1000.0);
    }
    msg.printf("# Entspricht einer Empfindlichkeit von %.3f mV/V bei %.0f kg", sensitivity, RATED_LOAD_G / 1000.0);
    msg.println((sensitivity < 0.8 || sensitivity > 2.4) ? F("  -> AUSSERHALB des erwarteten Bereichs 1,0-2,0 mV/V, bitte pruefen!")
                                            : F("  -> plausibel"));
    msg.println(F("# Mit 's' dauerhaft speichern."));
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

  // ----- ein Schritt des Rauschvergleichs -----
  if (compareIndex < COMPARE_MAX) compareResults[compareIndex] = e;
  printNoiseLine(e);
  compareIndex++;
  compareNext = true;          // Ratenwechsel erst in loop(), nicht mitten in der Verarbeitung
}

bool jobSample(const ADS1256::Sample &m) {
  if (job == JOB_NONE) return false;
  if (discardJob > 0) {
    discardJob--;            // Einschwingen nach Ratenwechsel
  } else {
    stat.add(m);
    if (stat.raw.n >= jobN) finishJob();
  }
  return true;
}

// ===========================================================================
// Rauschanalyse: Ausgabe
// ===========================================================================
static void printNoise(const NoiseResult &e) {
  const double uv = ads.microvoltsPerCount();
  const double absFactor = fabs((double)cfg.factor);
  const double ss = (double)e.maximum - (double)e.minimum;
  const char *uncalNote = cfg.calibrated ? "" : "  (g unkalibriert!)";

  msg.println(F("# ================= Rauschanalyse ================="));
  msg.printf("# Messungen:          %lu bei %.1f SPS (gemessen %.2f SPS), PGA %u, ungefiltert\n",
              (unsigned long)e.n, e.sps, e.rateActual, ads.gain());
  msg.printf("# Verlorene Werte:    %lu\n", (unsigned long)e.lost);
  msg.printf("# Mittelwert:         %.2f Counts = %.3f uV = %.2f g\n",
              e.mean, e.mean * uv, toGrams(e.mean));
  msg.printf("# Standardabweichung: %.3f Counts = %.4f uV = %.4f g%s\n",
              e.sigma, e.sigma * uv, e.sigma / absFactor, uncalNote);
  msg.printf("# Minimum:            %ld Counts = %.3f uV\n", (long)e.minimum, e.minimum * uv);
  msg.printf("# Maximum:            %ld Counts = %.3f uV\n", (long)e.maximum, e.maximum * uv);
  msg.printf("# Spitze-Spitze:      %.0f Counts = %.4f uV = %.4f g\n", ss, ss * uv, ss / absFactor);
  if (e.sigma > 0.0) {
    // bezogen auf den vollen ADC-Bereich von 2^24 Counts (+-2*Vref/PGA)
    msg.printf("# Effektive Aufloesung:   %.2f Bit (RMS, bezogen auf ADC-Vollbereich)\n",
                log2(16777216.0 / e.sigma));
    msg.printf("# Rauschfreie Aufloesung: %.2f Bit (6,6 Sigma)\n", log2(16777216.0 / (6.6 * e.sigma)));
    double parts = (double)RATED_LOAD_G * absFactor / e.sigma;
    msg.printf("# Bezogen auf %.0f kg:     %.0f Teile (1 Sigma) = %.2f Bit\n",
                RATED_LOAD_G / 1000.0, parts, log2(parts));
  } else {
    msg.println(F("# Effektive Aufloesung:   24 Bit (kein Rauschen messbar - Signal pruefen!)"));
  }
  if (e.sigma10 > 0.0) {
    // Gemessene Streuung der Mittelwerte über je 0,1 s: zeigt, was hohe
    // Datenrate + Mittelung im Vergleich zu einer niedrigen Datenrate bringt.
    msg.printf("# Nach Mittelung auf 10 SPS (%lu Bloecke): %.4f Counts = %.5f uV = %.5f g = %.2f Bit\n",
                (unsigned long)e.blocks, e.sigma10, e.sigma10 * uv, e.sigma10 / absFactor,
                log2(16777216.0 / e.sigma10));
  } else if (e.sps >= 20.0f) {
    msg.println(F("# Nach Mittelung auf 10 SPS: zu wenige Bloecke (mind. 5, also >= 0,5 s messen)"));
  }
  msg.println(F("# ================================================="));
}

// Maschinenlesbare Zeile (#CFG, für Auswertung am seriellen Port)
static void printNoiseLine(const NoiseResult &e) {
  const double uv = ads.microvoltsPerCount();
  const double absFactor = fabs((double)cfg.factor);
  double enob = e.sigma > 0.0 ? log2(16777216.0 / e.sigma) : 24.0;
  double nfb  = e.sigma > 0.0 ? log2(16777216.0 / (6.6 * e.sigma)) : 24.0;
  msg.printf("#RAUSCH rate=%g rate_ist=%.3f stufe=%g n=%lu verloren=%lu mittel=%.3f sigma=%.5f "
              "sigma_uv=%.6f sigma_g=%.6f enob=%.3f nfbit=%.3f sigma10=%.5f sigma10_g=%.6f pp=%ld clip=%u\n",
              e.sps, e.rateActual, roundf(e.sps / ads.clockFactor() * 10.0f) / 10.0f, (unsigned long)e.n, (unsigned long)e.lost, e.mean, e.sigma,
              e.sigma * uv, e.sigma / absFactor, enob, nfb, e.sigma10, e.sigma10 / absFactor,
              (long)(e.maximum - e.minimum), e.clip ? 1 : 0);
}

static void printCompareTable() {
  const double uv = ads.microvoltsPerCount();
  const double absFactor = fabs((double)cfg.factor);
  msg.println(F("# ============================== Rauschvergleich =============================="));
  msg.printf("# PGA %u, 1 Count = %.4f nV, Faktor %.4f Counts/g%s, WLAN %s\n", ads.gain(), uv * 1000.0,
              cfg.factor, cfg.calibrated ? "" : " (unkalibriert)", wifiOn ? "an" : "aus");
  msg.println(F("#     SPS |       n | verl. | sigma Cnt | sigma uV | sigma g  | ENOB  | NF-Bit | sigma g @10SPS"));
  for (uint8_t i = 0; i < compareIndex && i < COMPARE_MAX; i++) {
    const NoiseResult &e = compareResults[i];
    double enob = e.sigma > 0.0 ? log2(16777216.0 / e.sigma) : 24.0;
    double nfb  = e.sigma > 0.0 ? log2(16777216.0 / (6.6 * e.sigma)) : 24.0;
    char s10[16];
    if (e.sigma10 > 0.0) snprintf(s10, sizeof(s10), "%.5f", e.sigma10 / absFactor);
    else                 snprintf(s10, sizeof(s10), "-");
    msg.printf("# %7.1f | %7lu | %5lu | %9.3f | %8.4f | %8.4f | %5.2f | %6.2f | %s%s\n",
                e.sps, (unsigned long)e.n, (unsigned long)e.lost, e.sigma, e.sigma * uv,
                e.sigma / absFactor, enob, nfb, s10, e.clip ? "  UEBERSTEUERT" : "");
  }
  msg.println(F("# ENOB = log2(2^24 / sigma), NF-Bit = rauschfrei (6,6 sigma)."));
  msg.println(F("# sigma @10SPS = gemessene Streuung der 0,1-s-Mittelwerte (vergleichbar ueber alle Raten)."));
  msg.println(F("# ============================================================================="));
}

// ===========================================================================
// Rauschvergleich über mehrere Datenraten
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
  compareDone    = 0;              // compareResults wird jetzt überschrieben
  compareStartCode = cfg.drateCode;
  for (uint8_t i = 0; i < count; i++) compareRates[i] = rates[i];
  compareActive  = true;
  compareNext = true;          // erster Schritt in loop()
  msg.printf("# Rauschvergleich: %u Datenraten, je %.1f s. Zelle unbelastet und ruhig lassen! Abbruch mit 'x'.\n",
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
    abortJob("Datenrate konnte nicht gesetzt werden");
    return;
  }
  float sps = ads.sampleRate();
  uint32_t n = (uint32_t)lroundf(sps * compareSeconds);
  if (n < 50) n = 50;
  // Einschwingen nach dem Ratenwechsel: ca. 50 ms bzw. mindestens 3 Werte verwerfen
  uint32_t discard = (uint32_t)lroundf(sps * 0.05f);
  if (discard < 3) discard = 3;
  startJob(JOB_COMPARE, n, discard);
}

static void compareFinish(bool aborted) {
  compareActive = false;
  compareNext = false;
  if (compareIndex > 0) printCompareTable();
  if (aborted) {
    msg.println(F("# Rauschvergleich abgebrochen."));
  } else {
    compareDone = (uint8_t)min<uint32_t>(compareIndex, COMPARE_MAX);
    compareTimeMs = millis();
  }
  // Ursprüngliche Datenrate wiederherstellen
  if (cfg.drateCode != compareStartCode) {
    setRate(compareStartCode, true);
  }
}
