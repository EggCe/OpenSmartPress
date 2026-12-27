#include "filter.h"

#include <math.h>
#include "adc.h"
#include "einstellungen.h"

static constexpr uint16_t FILTER_BLOCKS = 256;   // max. Anzahl Blöcke im Glättungsfilter

static int64_t  filterBlock[FILTER_BLOCKS];
static uint16_t filterK = 1;            // Anzahl Blöcke im Fenster
static uint32_t filterBlockLen = 1;     // Rohwerte pro Block
static uint16_t filterIndex = 0;
static uint16_t filterCount = 0;       // gefüllte Blöcke (<= filterK)
static int64_t  filterSum = 0;        // Summe der gefüllten Blöcke
static int64_t  filterBlockSum = 0;   // laufender, noch unvollständiger Block
static uint32_t filterBlockN = 0;
static int32_t  filterLast = 0;      // letzter Rohwert (Ausgabe, solange noch kein Block voll ist)

// Filterparameter aus Glättungszeit und Datenrate berechnen, Filter leeren.
void filterReset() {
  uint32_t n = (uint32_t)lroundf(ads.sampleRate() * (float)cfg.filterMs / 1000.0f);  // Werte im Fenster
  if (n < 1) n = 1;
  if (n <= FILTER_BLOCKS) {
    filterBlockLen = 1;
    filterK = (uint16_t)n;
  } else {
    filterBlockLen = (n + FILTER_BLOCKS - 1) / FILTER_BLOCKS;   // aufrunden
    uint32_t k = (n + filterBlockLen / 2) / filterBlockLen;
    filterK = (uint16_t)((k < 1) ? 1 : (k > FILTER_BLOCKS ? FILTER_BLOCKS : k));
  }
  filterIndex = 0;
  filterCount = 0;
  filterSum = 0;
  filterBlockSum = 0;
  filterBlockN = 0;
}

void filterUpdate(int32_t x) {
  filterLast = x;
  filterBlockSum += x;
  if (++filterBlockN < filterBlockLen) return;   // Block noch nicht voll

  // Block fertig -> in das gleitende Fenster übernehmen
  if (filterCount >= filterK) {
    filterSum -= filterBlock[filterIndex];      // ältesten Block entfernen
  } else {
    filterCount++;
  }
  filterBlock[filterIndex] = filterBlockSum;
  filterSum += filterBlockSum;
  filterIndex = (uint16_t)((filterIndex + 1) % filterK);
  filterBlockSum = 0;
  filterBlockN = 0;
}

// Geglätteter Wert in Counts. Division nur bei Bedarf (kein FPU!)
double filterMean() {
  if (filterCount == 0) return (double)filterLast;
  return (double)filterSum / ((double)filterCount * (double)filterBlockLen);
}

// tatsächliche Fensterlänge in Sekunden (nach Rundung auf ganze Werte/Blöcke)
double filterSeconds() {
  return (double)filterK * (double)filterBlockLen / (double)ads.sampleRate();
}

uint16_t filterBlocks()     { return filterK; }
uint32_t filterBlockLength() { return filterBlockLen; }

double toGrams(double counts) {
  return (counts - cfg.tare) / (double)cfg.factor;
}
