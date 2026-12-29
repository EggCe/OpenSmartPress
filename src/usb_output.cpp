#include "usb_output.h"

#include "config.h"
#include "message.h"
#include "frame.h"
#include "settings.h"
#include "adc.h"
#include "filter.h"
#include "version.h"

// Output buffer for CSV and binary data (sent over USB in blocks)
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

// Machine-readable configuration line: everything a PC needs for the conversion.
// grams = (raw - tare) / factor,  uV = raw * uv_count
void sendCfg() {
  flushOutput();                  // keep the order
  msg.printf("#CFG rate=%g pga=%u vref=%.4f uv_count=%.9g tare=%.3f factor=%.6f calibrated=%u "
              "mode=%u filter_s=%.3f rated_load_g=%.0f spi_hz=%lu rate_name=%g clock_hz=%.0f fw=%s fw_date=%s\n",
              ads.sampleRate(), ads.gain(), VREF_V, ads.microvoltsPerCount(), cfg.tare, cfg.factor,
              cfg.calibrated, cfg.mode, cfg.filterMs / 1000.0, RATED_LOAD_G, (unsigned long)ads.spiClock(),
              ads.rateName(), ads.clockHz(), FW_VERSION, fwDate());
}

// Readable and plotter: weight from the filter. CSV and binary: raw values only.
// These data streams go to USB only, not into the web log.
void outputSample(const ADS1256::Sample &m) {
  switch (cfg.mode) {
    case MODE_READABLE: {
      uint32_t now = millis();
      if (now - lastOutputMs < 250) return;       // 4 lines per second
      lastOutputMs = now;
      double filtered = filterMean();
      Serial.printf("Raw: %9ld | %11.3f uV | %9.4f kg%s\n", (long)m.counts,
                    ads.countsToMicrovolts(filtered), toGrams(filtered) / 1000.0,
                    cfg.calibrated ? "" : "  (not calibrated)");
      break;
    }

    case MODE_CSV: {                                  // every sample, integers only
      char z[40];
      int n = snprintf(z, sizeof(z), "%lu,%lu,%ld\n", (unsigned long)m.seq,
                       (unsigned long)m.tMicros, (long)m.counts);
      if (n > 0) bufferOutput(z, (uint16_t)n);
      break;
    }

    case MODE_PLOTTER: {
      uint32_t now = millis();
      if (now - lastOutputMs < 10) return;        // at most 100 points per second
      lastOutputMs = now;
      Serial.printf("gram_raw:%.2f,gram_filtered:%.2f\n", toGrams((double)m.counts), toGrams(filterMean()));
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
    case MODE_OFF:     msg.println(F("# Output off.")); break;
    case MODE_READABLE:  msg.println(F("# Output: readable (4x per second).")); break;
    case MODE_CSV:     msg.println(F("# Output: CSV, every sample as raw value (conversion: see #CFG)."));
                        msg.println(F("# seq = sequence number, t_us = timestamp (overflows after approx. 71 min)"));
                        Serial.println(F("seq,t_us,raw")); break;
    case MODE_PLOTTER: msg.println(F("# Output: serial plotter (max. 100 points/s).")); break;
    case MODE_BINARY:  msg.println(F("# Output: binary (8-byte frames).")); break;
  }
  sendCfg();
}
