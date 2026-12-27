#include "livedaten.h"

#include <math.h>
#include "../adc.h"
#include "../filter.h"

static constexpr float GRAPH_POINTS_PER_S = 50.0f;

// --- Diagrammpunkte ---
GraphPoint           points[POINTS_SIZE];
uint32_t        pointCounter = 0;
uint32_t        graphLength = 1;
static uint32_t graphN = 0;
static int64_t  graphSum = 0;
static int32_t  graphMin = 0, graphMax = 0;
static uint64_t tExtended = 0;                // 64-Bit-Zeit in µs (ohne Überlauf)
static uint32_t tLastRaw = 0;
static bool     timeStart = true;

// --- Live-Statistik ---
static Statistics webStat;
NoiseResult   webResult;
uint32_t         webResultId = 0;
float            webStatSec = 2.0f;
static uint32_t  webStatN = 200;
static bool      webClip = false;
static Welford   webSmooth;                     // Streuung des geglätteten Signals (je Graphpunkt)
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
  // 64-Bit-Zeit aus den 32-Bit-µs-Zeitstempeln (läuft sonst nach 71 min über)
  if (timeStart) {
    timeStart = false;
    tExtended = m.tMicros;
  } else {
    tExtended += (uint32_t)(m.tMicros - tLastRaw);
  }
  tLastRaw = m.tMicros;

  // Diagrammpunkt: Mittel, Minimum und Maximum über graphLength Werte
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
    const double g = filterMean();             // geglätteter Wert, ca. 50x pro Sekunde
    p.smoothed = (float)g;
    webSmooth.add(g);
    pointCounter++;
    graphN = 0;
  }

  // Live-Statistik über die volle Datenrate
  webStat.add(m);
  if (webStat.raw.n >= webStatN) {
    webResult = noiseResult(webStat, webClip);
    webResultSmooth = (webSmooth.n >= 5) ? webSmooth.stdDev() : 0.0;
    webResultId++;
    webStatReset();
  }
}
