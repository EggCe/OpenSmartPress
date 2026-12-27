#include "livedaten.h"

#include <math.h>
#include "../adc.h"
#include "../filter.h"

static constexpr float GRAPH_POINTS_PER_S = 50.0f;

// --- Graph points ---
GraphPoint           points[POINTS_SIZE];
uint32_t        pointCounter = 0;
uint32_t        graphLength = 1;
static uint32_t graphN = 0;
static int64_t  graphSum = 0;
static int32_t  graphMin = 0, graphMax = 0;
static uint64_t tExtended = 0;                // 64-bit time in µs (without overflow)
static uint32_t tLastRaw = 0;
static bool     timeStart = true;

// --- Live statistics ---
static Statistics webStat;
NoiseResult   webResult;
uint32_t         webResultId = 0;
float            webStatSec = 2.0f;
static uint32_t  webStatN = 200;
static bool      webClip = false;
static Welford   webSmooth;                     // scatter of the smoothed signal (per graph point)
double           webResultSmooth = 0.0;

void graphReset() {
  float sps = ads.sampleRate();
  uint32_t n = (uint32_t)lroundf(sps / GRAPH_POINTS_PER_S);
  graphLength = (n < 1) ? 1 : n;
  graphN = 0;
}

void webStatReset() {
  webStat.reset(blockLength10());
  uint32_t n = (uint32_t)lroundf(ads.sampleRate() * webStatSec);
  webStatN = (n < 10) ? 10 : n;
  webClip = false;
  webSmooth.reset();
}

void liveTimeRestart() {
  timeStart = true;
}

void webClipped() {
  webClip = true;
}

void webRecord(const ADS1256::Sample &m) {
  // 64-bit time from the 32-bit µs timestamps (which otherwise wrap after 71 min)
  if (timeStart) {
    timeStart = false;
    tExtended = m.tMicros;
  } else {
    tExtended += (uint32_t)(m.tMicros - tLastRaw);
  }
  tLastRaw = m.tMicros;

  // Graph point: mean, minimum and maximum over graphLength values
  if (graphN == 0) {
    graphSum = 0;
    graphMin = graphMax = m.counts;
  }
  graphSum += m.counts;
  if (m.counts < graphMin) graphMin = m.counts;
  if (m.counts > graphMax) graphMax = m.counts;
  if (++graphN >= graphLength) {
    GraphPoint &p = points[pointCounter & (POINTS_SIZE - 1)];
    p.tMs     = (uint32_t)(tExtended / 1000u);
    p.mean  = (float)((double)graphSum / (double)graphN);
    p.minimum = graphMin;
    p.maximum = graphMax;
    const double g = filterMean();             // smoothed value, approx. 50x per second
    p.smoothed = (float)g;
    webSmooth.add(g);
    pointCounter++;
    graphN = 0;
  }

  // Live statistics at the full data rate
  webStat.add(m);
  if (webStat.raw.n >= webStatN) {
    webResult = noiseResult(webStat, webClip);
    webResultSmooth = (webSmooth.n >= 5) ? webSmooth.stdDev() : 0.0;
    webResultId++;
    webStatReset();
  }
}
