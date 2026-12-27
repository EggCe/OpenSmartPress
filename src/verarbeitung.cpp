#include "verarbeitung.h"

#include <math.h>
#include "konfig.h"
#include "meldung.h"
#include "einstellungen.h"
#include "adc.h"
#include "filter.h"
#include "auftraege.h"
#include "usb_ausgabe.h"
#include "presse.h"
#include "treiber/Antrieb.h"
#include "web/livedaten.h"

// Monitoring
static uint8_t  warnLevel = 0;            // 0 = ok, 1 = >= 100 %, 2 = >= 120 %
static bool     adcClip = false;
static uint32_t clipLastMs = 0;
static uint32_t lastWarningMs = 0;

// Zero point at rest (drift, noise) for the MCP diagnosis
static ZeroHistory zeroPoint;
static uint32_t         sampleMs = 0;       // millis() when fetching (for all values of this call)
static bool             sampleQuiet = false;

const ZeroHistory &zeroHistory() { return zeroPoint; }

// DRDY timeout
static uint32_t lastMeasurementMs = 0;
static bool     timeoutActive = false;
static uint32_t lastTimeoutReportMs = 0;

void sampleTimeoutRestart(bool resetReport) {
  lastMeasurementMs = millis();
  if (resetReport) timeoutActive = false;
}

// ===========================================================================
// Monitoring: overload of the cell and clipping of the ADC
// ===========================================================================
static void monitorLoad(int32_t raw) {
  uint32_t now = millis();
  bool immediately = false;

  // --- ADC clipping ---
  if (ADS1256::isClipped(raw)) {
    clipLastMs = now;
    jobClipped();
    webClipped();
    if (!adcClip) { adcClip = true; immediately = true; }
  } else if (adcClip && now - clipLastMs > 500) {
    adcClip = false;
    msg.println(F("# ADC nicht mehr uebersteuert."));
  }

  // --- Load (unfiltered single value, so that the warning comes immediately) ---
  double load = fabs(toGrams((double)raw));
  uint8_t newVal;
  if (load >= ALARM_LIMIT_G)                                        newVal = 2;
  else if (warnLevel == 2 && load >= ALARM_LIMIT_G * WARN_HYSTERESIS) newVal = 2;
  else if (load >= WARN_LIMIT_G)                                    newVal = 1;
  else if (warnLevel >= 1 && load >= WARN_LIMIT_G * WARN_HYSTERESIS)  newVal = 1;
  else                                                              newVal = 0;

  if (newVal > warnLevel) immediately = true;
  if (newVal == 0 && warnLevel > 0) msg.println(F("# Last wieder unter 100 % Nennlast."));
  if (newVal != warnLevel) {
    // Pico 2 W: the LED is on the WLAN chip, switching is slow -> only when the state changes
    digitalWrite(LED_BUILTIN, newVal > 0 ? HIGH : LOW);
    warnLevel = newVal;
  }

  // --- Messages: immediately when it gets worse, otherwise at most once per second ---
  if (!(adcClip || warnLevel > 0)) return;
  if (!immediately && now - lastWarningMs < 1000) return;
  lastWarningMs = now;

  if (adcClip) {
    msg.printf("# !!! ADC UEBERSTEUERT (Rohwert %ld) - Bruecke/Verdrahtung pruefen (Aderbruch, Kurzschluss)!\n", (long)raw);
    return;   // the load value is invalid then anyway
  }
  const char *note = cfg.calibrated ? "" : " [Faktor unkalibriert]";
  if (warnLevel == 2) {
    msg.printf("# !!!!!! UEBERLAST: %.2f kg >= 120 %% Nennlast - SOFORT ENTLASTEN !!!!!!%s\n", load / 1000.0, note);
  } else {
    msg.printf("# ! Warnung: %.2f kg >= 100 %% Nennlast%s\n", load / 1000.0, note);
  }
}

// ===========================================================================
// Processing a new sample
// ===========================================================================
static void processAdcSample(const ADS1256::Sample &m) {
  filterUpdate(m.counts);
  monitorLoad(m.counts);
  webRecord(m);
  zeroPoint.sample(m.counts, sampleMs, sampleQuiet && !ADS1256::isClipped(m.counts));

  // During a job, only keep the data streams (CSV/binary) running
  if (jobSample(m) && cfg.mode != MODE_CSV && cfg.mode != MODE_BINARY) return;
  outputSample(m);
}

// DRDY timeout: no sample for longer than 3 periods + 100 ms?
static void checkTimeout() {
  uint32_t limit = (uint32_t)(3000.0f / ads.sampleRate()) + 100;
  uint32_t now = millis();
  if (now - lastMeasurementMs <= limit) return;
  if (timeoutActive && now - lastTimeoutReportMs < 2000) return;
  timeoutActive = true;
  lastTimeoutReportMs = now;
  msg.printf("# FEHLER: DRDY-Timeout - seit %lu ms kein Messwert (DRDY-Leitung/Versorgung pruefen, ggf. 'init').\n",
              (unsigned long)(now - lastMeasurementMs));
  abortJob("DRDY-Timeout");
}

void fetchSamples() {
  if (!adsOk) return;

  // Process all pending samples (limited, so that commands get their turn quickly)
  ADS1256::Sample m;
  uint16_t count = 0;
  sampleMs = millis();
  sampleQuiet = !drive::busy() && !pressRunning() && !jobRunning();
  while (count < 1024 && !compareDue() && ads.popSample(m)) {
    processAdcSample(m);
    count++;
  }
  flushOutput();

  if (count > 0) {
    lastMeasurementMs = millis();
    if (timeoutActive) {
      timeoutActive = false;
      msg.println(F("# Messwerte kommen wieder."));
    }
  } else if (!compareDue()) {
    checkTimeout();
  }
}
