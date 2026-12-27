#include "filter.h"

#include <math.h>
#include "adc.h"
#include "einstellungen.h"

static constexpr uint16_t FILTER_BLOCKS = 256;   // max. number of blocks in the smoothing filter

static int64_t  filterBlock[FILTER_BLOCKS];
static uint16_t filterK = 1;            // number of blocks in the window
static uint32_t filterBlockLen = 1;     // raw values per block
static uint16_t filterIndex = 0;
static uint16_t filterCount = 0;       // filled blocks (<= filterK)
static int64_t  filterSum = 0;        // sum of the filled blocks
static int64_t  filterBlockSum = 0;   // current, still incomplete block
static uint32_t filterBlockN = 0;
static int32_t  filterLast = 0;      // last raw value (output as long as no block is full)

// Calculate the filter parameters from smoothing time and data rate, clear the filter.
void filterReset() {
  uint32_t n = (uint32_t)lroundf(ads.sampleRate() * (float)cfg.filterMs / 1000.0f);  // values in the window
  if (n < 1) n = 1;
  if (n <= FILTER_BLOCKS) {
    filterBlockLen = 1;
    filterK = (uint16_t)n;
  } else {
    filterBlockLen = (n + FILTER_BLOCKS - 1) / FILTER_BLOCKS;   // round up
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
  if (++filterBlockN < filterBlockLen) return;   // block not full yet

  // Block complete -> move it into the sliding window
  if (filterCount >= filterK) {
    filterSum -= filterBlock[filterIndex];      // remove the oldest block
  } else {
    filterCount++;
  }
  filterBlock[filterIndex] = filterBlockSum;
  filterSum += filterBlockSum;
  filterIndex = (uint16_t)((filterIndex + 1) % filterK);
  filterBlockSum = 0;
  filterBlockN = 0;
}

// Smoothed value in counts. Division only when needed (no FPU!)
double filterMean() {
  if (filterCount == 0) return (double)filterLast;
  return (double)filterSum / ((double)filterCount * (double)filterBlockLen);
}

// actual window length in seconds (after rounding to whole values/blocks)
double filterSeconds() {
  return (double)filterK * (double)filterBlockLen / (double)ads.sampleRate();
}

uint16_t filterBlocks()     { return filterK; }
uint32_t filterBlockLength() { return filterBlockLen; }

double toGrams(double counts) {
  return (counts - cfg.tare) / (double)cfg.factor;
}
