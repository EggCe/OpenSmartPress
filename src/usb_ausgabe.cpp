#include "usb_ausgabe.h"

#include "konfig.h"
#include "meldung.h"
#include "rahmen.h"
#include "einstellungen.h"
#include "adc.h"
#include "filter.h"
#include "version.h"

// Ausgabepuffer für CSV- und Binärdaten (wird in Blöcken über USB gesendet)
static uint8_t  outBuf[1024];
static uint16_t outLen = 0;
static uint32_t lastOutputMs = 0;

void flushOutput() {
  if (outLen == 0) return;
  Serial.write(outBuf, outLen);
  outLen = 0;
}

static void bufferOutput(const void *data, uint16_t n) {
  if (outLen + n > sizeof(outBuf)) flushOutput();
  memcpy(outBuf + outLen, data, n);
  outLen = (uint16_t)(outLen + n);
}

// Maschinenlesbare Konfigurationszeile: alles, was der PC zur Umrechnung braucht.
// Gramm = (roh - tara) / faktor,  uV = roh * uv_count
void sendCfg() {
  flushOutput();                  // Reihenfolge wahren
  msg.printf("#CFG rate=%g pga=%u vref=%.4f uv_count=%.9g tara=%.3f faktor=%.6f kalibriert=%u "
              "modus=%u filter_s=%.3f nennlast_g=%.0f spi_hz=%lu stufe=%g takt_hz=%.0f fw=%s fw_datum=%s\n",
              ads.sampleRate(), ads.gain(), VREF_V, ads.microvoltsPerCount(), cfg.tare, cfg.factor,
              cfg.calibrated, cfg.mode, cfg.filterMs / 1000.0, RATED_LOAD_G, (unsigned long)ads.spiClock(),
              ads.rateName(), ads.clockHz(), FW_VERSION, fwDate());
}

// Lesbar und Plotter: Gewicht aus dem Filter. CSV und Binär: nur Rohwerte.
// Diese Datenströme gehen nur an USB, nicht ins Web-Log.
void outputSample(const ADS1256::Sample &m) {
  switch (cfg.mode) {
    case MODE_READABLE: {
      uint32_t now = millis();
      if (now - lastOutputMs < 250) return;       // 4 Zeilen pro Sekunde
      lastOutputMs = now;
      double filtered = filterMean();
      Serial.printf("Roh: %9ld | %11.3f uV | %9.4f kg%s\n", (long)m.counts,
                    ads.countsToMicrovolts(filtered), toGrams(filtered) / 1000.0,
                    cfg.calibrated ? "" : "  (unkalibriert)");
      break;
    }

    case MODE_CSV: {                                  // jeder Messwert, nur Ganzzahlen
      char z[40];
      int n = snprintf(z, sizeof(z), "%lu,%lu,%ld\n", (unsigned long)m.seq,
                       (unsigned long)m.tMicros, (long)m.counts);
      if (n > 0) bufferOutput(z, (uint16_t)n);
      break;
    }

    case MODE_PLOTTER: {
      uint32_t now = millis();
      if (now - lastOutputMs < 10) return;        // höchstens 100 Punkte pro Sekunde
      lastOutputMs = now;
      Serial.printf("Gramm_roh:%.2f,Gramm_gefiltert:%.2f\n", toGrams((double)m.counts), toGrams(filterMean()));
      break;
    }

    case MODE_BINARY: {
      uint8_t f[FRAME_LENGTH];
      binaryFrame(f, m.seq, m.counts);
      bufferOutput(f, sizeof(f));
      break;
    }

    default:
      break;
  }
}

void setMode(uint8_t m) {
  flushOutput();
  cfg.mode = m;
  switch (m) {
    case MODE_OFF:     msg.println(F("# Ausgabe aus.")); break;
    case MODE_READABLE:  msg.println(F("# Ausgabe: lesbar (4x pro Sekunde).")); break;
    case MODE_CSV:     msg.println(F("# Ausgabe: CSV, jeder Messwert als Rohwert (Umrechnung siehe #CFG)."));
                        msg.println(F("# seq = laufende Nummer, t_us = Zeitstempel (laeuft nach ca. 71 min ueber)"));
                        Serial.println(F("seq,t_us,roh")); break;
    case MODE_PLOTTER: msg.println(F("# Ausgabe: Serieller Plotter (max. 100 Punkte/s).")); break;
    case MODE_BINARY:  msg.println(F("# Ausgabe: binaer (8-Byte-Rahmen).")); break;
  }
  sendCfg();
}
