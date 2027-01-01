#include "press.h"

#include <math.h>
#include "config.h"
#include "message.h"
#include "settings.h"
#include "adc.h"
#include "jobs.h"
#include "motor.h"
#include "statistics.h"

static constexpr uint8_t END_N = 64;            // samples for end and hold force (max.)

// ----- Sequence -----
static bool     active = false;
static uint32_t startMs = 0;
static uint32_t liveId = 0;
static float    absFactor = 1.0f;                       // |factor| at the start
static float    spmm = 1.0f;
static int32_t  startStep = 0;                // start of pressing (steps)
static uint32_t sectionSteps = 1;           // steps per point
static uint16_t sections = 1;
static uint32_t lostStart = 0;

// ----- Curve -----
static PressPoint points[PRESS_POINTS_MAX];
static uint16_t   pointCount = 0;               // finished points (including empty ones)
static int32_t    curIndex = -1;                 // section currently being collected
static double     curSum = 0.0;
static uint32_t   curN = 0;
static uint32_t   curTms = 0;

// ----- Statistics -----
static bool     firstSample = true;
static uint32_t t0Us = 0, tLastUs = 0, tContactUs = 0;
static bool     contact = false;
static int32_t  contactStep = 0;
static float    contactN = 1.0f;
static Welford  wf;
static float    fMin = 0, fMax = 0;
static float    fMaxTotal = -1e9f;
static int32_t  fMaxStep = 0;
static double   workNmm = 0.0;
static int32_t  lastStep = 0;
static float    end[END_N], hold[END_N];
static uint8_t  endN = 0, endI = 0, holdN = 0, holdI = 0, meanN = 20;
static uint32_t samples = 0;

// ----- Raw data for the browser -----
static RawSample raw[RAW_N];
static uint32_t rawId = 0, rawCount = 0, rawT0 = 0, rawNr = 0;
static uint16_t rawBatch = 0;
static float    rawSps = 0.0f;

bool pressRunning() { return active; }
uint16_t          pressLiveCount()  { return pointCount; }
const PressPoint *pressLivePoints()  { return points; }
float             pressLiveStartMm() { return (startStep + 0.5f * sectionSteps) / spmm; }
float             pressLivePointMm() { return sectionSteps / spmm; }
uint32_t          pressLiveId()      { return liveId; }
const RawSample   *pressRawBuffer()   { return raw; }

RawInfo pressRawInfo() {
  RawInfo r;
  r.id = rawId; r.count = rawCount; r.t0 = rawT0; r.startStep = startStep;
  r.spmm = spmm; r.absFactor = absFactor; r.sps = rawSps; r.nr = rawNr; r.batchId = rawBatch; r.run = active;
  return r;
}

// ===========================================================================
// Preconditions
// ===========================================================================
bool pressReady(char *reason, size_t n) {
  const drive::Status s = drive::status();
  const char *g = nullptr;
  if (!adsOk || !ads.isContinuous())             g = "ADC not measuring ('init')";
  else if (ads.sampleRate() < 500.0f)            g = "Data rate below 500 SPS ('r 2000')";
  else if (!cfg.calibrated && !motorSimulation()) g = "Scale not calibrated ('k <g>')";
  else if (mot.stepsPerMm <= 0.0f)            g = "Drive not set up ('mp spmm')";
  else if (!(cfg.setupFlags & SETUP_DRIVE_CHECKED) && !motorSimulation()) g = "Drive not checked (setup)";
  else if (!motorEndpointCurrent() || !s.referenced) g = "Stroke not calibrated (needed after every power-on)";
  else if (motorDieStopMode() && motorCompliance() <= 0.0f) g = "Seating to the die stop needs a compliance ('mp compl')";
  else if (!batchActive())                      g = "No active batch";
  else if (!storageEnoughForPress())          g = "Storage full - export and delete batches";
  else if (jobRunning())                      g = "Job running (tare, calibration, noise test)";
  else if (active || drive::busy())     g = "Drive moving";
  else if (s.alarm)                              g = "Driver reports an alarm";
  else if (s.sensor)                             g = "Sensor fault (reading clipped/frozen)";
  else if (s.position >= mot.calEnd)            g = "Drive is not above the endpoint ('mot up <mm>')";
  if (g && reason) snprintf(reason, n, "%s", g);
  return g == nullptr;
}

// ===========================================================================
// Start
// ===========================================================================
bool pressStart(const char *source) {
  char reason[80];
  if (!pressReady(reason, sizeof(reason))) {
    msg.printf("# Pressing not possible: %s.\n", reason);
    return false;
  }
  const drive::Status s = drive::status();
  spmm = mot.stepsPerMm;
  absFactor = fabsf(cfg.factor);
  contactN = mot.contactG * N_PER_GRAM;

  // Press range as on core 1: from the approach point or from the current position
  const int32_t approach = -(int32_t)lroundf(pres.approachMm * spmm);
  startStep = (s.position < approach && approach < mot.calEnd) ? approach : s.position;
  // With compliance compensation core 1 moves up to motorPressEndMax() (at maximum force)
  const uint32_t travel = (uint32_t)(motorPressEndMax() - startStep);
  sectionSteps = (travel + PRESS_POINTS_MAX - 1) / PRESS_POINTS_MAX;
  if (sectionSteps < 1) sectionSteps = 1;
  sections = (uint16_t)((travel + sectionSteps - 1) / sectionSteps);
  if (sections < 1) sections = 1;

  // Empty the buffer and reset the statistics
  drive::PressSample p;
  while (drive::getRecorded(p)) { }
  lostStart = drive::recordingLost();
  pointCount = 0; curIndex = -1; curSum = 0.0; curN = 0;
  firstSample = true; contact = false; wf.reset();
  fMaxTotal = -1e9f; workNmm = 0.0; endN = endI = holdN = holdI = 0; samples = 0;
  meanN = (uint8_t)constrain(lroundf(ads.sampleRate() * 0.01f), 1L, (long)END_N);   // approx. 10 ms
  rawId++; rawCount = 0; rawNr = 0; rawBatch = 0; rawSps = ads.sampleRate();

  if (!driveSend(drive::CommandType::PRESS, 0)) return false;
  active = true;
  startMs = millis();
  liveId++;
  msg.printf("# Press %lu started (%s): to %.3f mm%s at %.2f mm/s%s%s.\n",
              (unsigned long)(batchActiveCount() + 1), source, mot.calEnd / spmm,
              motorDieStopMode() ? ", on to the die stop" : motorCompliance() > 0.0f ? " + compliance compensation" : "", pres.vPressMmS,
              startStep > s.position ? ", after a rapid approach" : "", motorSimulation() ? " - SIMULATION" : "");
  return true;
}

// ===========================================================================
// Process samples
// ===========================================================================
static void finishSection() {
  if (curIndex < 0) return;
  while (pointCount < (uint16_t)curIndex && pointCount < PRESS_POINTS_MAX) {   // skipped sections
    points[pointCount].force = POINT_EMPTY;
    points[pointCount].tMs = 0;
    pointCount++;
  }
  if (pointCount < PRESS_POINTS_MAX && curN > 0) {
    const float f = (float)(curSum / curN);
    long k = lroundf(f / FORCE_N_PER_STEP);
    if (k > INT16_MAX) k = INT16_MAX;
    if (k < INT16_MIN + 1) k = INT16_MIN + 1;
    points[pointCount].force = (int16_t)k;
    points[pointCount].tMs = (uint16_t)(curTms > 65535 ? 65535 : curTms);
    pointCount++;
  }
  curSum = 0.0;
  curN = 0;
}

// Compact sample into the raw data buffer (the browser fetches it via /press/raw)
static void recordRaw(const drive::PressSample &p) {
  if (rawCount == 0) rawT0 = p.tMicros;
  RawSample &r = raw[rawCount & (RAW_N - 1)];
  r.t4 = (uint16_t)(p.tMicros >> 2);
  const int32_t l = constrain(p.load, -0x800000L, 0x7FFFFFL);
  r.load[0] = (uint8_t)l; r.load[1] = (uint8_t)(l >> 8); r.load[2] = (uint8_t)(l >> 16);
  const int32_t d = constrain(p.position - startStep, -0x400000L, 0x3FFFFFL);
  const uint32_t w = ((uint32_t)d & 0x7FFFFFu) | (p.phase == drive::PHASE_HOLDING ? 0x800000u : 0u);
  r.pos[0] = (uint8_t)w; r.pos[1] = (uint8_t)(w >> 8); r.pos[2] = (uint8_t)(w >> 16);
  rawCount++;
}

static void processSample(const drive::PressSample &p) {
  recordRaw(p);
  const float f = (float)p.load / absFactor * N_PER_GRAM;   // force in N
  samples++;
  if (firstSample) { firstSample = false; t0Us = p.tMicros; lastStep = p.position; }

  if (f > fMaxTotal) { fMaxTotal = f; fMaxStep = p.position; }

  if (p.phase == drive::PHASE_HOLDING) {
    hold[holdI] = f; holdI = (uint8_t)((holdI + 1) % meanN); if (holdN < meanN) holdN++;
    return;
  }

  // ----- Pressing -----
  tLastUs = p.tMicros;
  if (!contact && f >= contactN) { contact = true; contactStep = p.position; tContactUs = p.tMicros; }
  if (contact) {
    if (wf.n == 0) { fMin = fMax = f; }
    if (f < fMin) fMin = f;
    if (f > fMax) fMax = f;
    wf.add(f);
    workNmm += (double)f * (double)(p.position - lastStep) / spmm;
  }
  lastStep = p.position;
  end[endI] = f; endI = (uint8_t)((endI + 1) % meanN); if (endN < meanN) endN++;

  // path section
  int32_t idx = (int32_t)((p.position - startStep) / (int32_t)sectionSteps);
  if (idx < 0) idx = 0;
  if (idx >= sections) idx = sections - 1;
  if (idx != curIndex) {
    finishSection();
    curIndex = idx;
    curTms = (p.tMicros - t0Us) / 1000u;
  }
  curSum += f;
  curN++;
}

void pressStep() {
  if (!active) return;
  drive::PressSample p;
  uint16_t n = 0;
  while (n < 1024 && drive::getRecorded(p)) { processSample(p); n++; }
}

// ===========================================================================
// End: statistics, message, saving
// ===========================================================================
static float mean(const float *v, uint8_t n) {
  if (n == 0) return 0.0f;
  double s = 0;
  for (uint8_t i = 0; i < n; i++) s += v[i];
  return (float)(s / n);
}

static void finishPress(PressStatus status, drive::StopReason reason, int32_t endStep) {
  drive::PressSample p;
  while (drive::getRecorded(p)) processSample(p);   // rest from the buffer
  finishSection();
  active = false;
  liveId++;

  // Rejected immediately (e.g. alarm) and nothing measured: do not save as a press
  if (samples == 0 && status == PRESS_ABORTED) {
    msg.printf("# Press not started: %s\n", drive::stopText(reason));
    return;
  }

  PressHeader k;
  memset(&k, 0, sizeof(k));
  k.timestamp       = timeNow();
  k.endReason   = (uint8_t)reason;
  k.status     = status;
  k.contact    = contact ? 1 : 0;
  k.simulated  = motorSimulation() ? 1 : 0;
  k.startMm    = pressLiveStartMm();
  k.pointMm    = pressLivePointMm();
  k.contactMm  = contact ? contactStep / spmm : NAN;
  k.endMm      = endStep / spmm;
  k.depthMm    = contact ? (endStep - contactStep) / spmm : NAN;
  k.fmaxN      = samples ? fMaxTotal : NAN;
  k.fmaxMm     = fMaxStep / spmm;
  k.fendN      = endN ? mean(end, endN) : NAN;
  k.fholdN     = holdN ? mean(hold, holdN) : NAN;
  k.fmeanN   = wf.n ? (float)wf.mean : NAN;
  k.fsigmaN    = wf.n > 1 ? (float)wf.stdDev() : NAN;
  k.fminN      = wf.n ? fMin : NAN;
  k.frangeN   = wf.n ? fMax - fMin : NAN;
  k.workJ    = (float)(workNmm / 1000.0);
  k.pressTimeS = samples ? (tLastUs - (contact ? tContactUs : t0Us)) * 1e-6f : NAN;
  k.cycleTimeS = (millis() - startMs) / 1000.0f;
  k.samples     = samples;
  k.lost   = drive::recordingLost() - lostStart;
  k.tare       = (float)cfg.tare;
  k.factor     = cfg.factor;
  k.stepsPerMm = spmm;
  k.sps        = ads.sampleRate();
  k.calDepth   = mot.calDepth;
  k.calEnd    = mot.calEnd;
  k.vPressMmS  = pres.vPressMmS;
  k.approachMm  = pres.approachMm;
  k.holdMs     = pres.holdMs;

  const bool saved = batchSavePress(k, points, pointCount);
  if (saved) { rawNr = k.nr; rawBatch = batchActive(); }
  const unsigned long nr = saved ? (unsigned long)k.nr : 0UL;
  if (status == PRESS_OK || status == PRESS_NOT_SEATED) {
    msg.printf("# Press %lu: Fmax %.1f N at %.3f mm, Fend %.1f N, contact %s, depth %.3f mm, "
                "work %.3f J, %.2f s (%s)\n", nr, k.fmaxN, k.fmaxMm, k.fendN,
                contact ? String(k.contactMm, 3).c_str() : "-", k.depthMm, k.workJ, k.pressTimeS,
                drive::stopText(reason));
    if (status == PRESS_NOT_SEATED) {
      msg.printf("# Press %lu NOT seated to the die stop: ended without a detected die stop - check the cartridge.\n", nr);
    }
  } else {
    msg.printf("# Press %lu ABORTED: %s%s\n", nr, drive::stopText(reason),
                status == PRESS_APPROACH_FORCE ? " already during the rapid approach - set the approach point ('mp approach') higher" : "");
  }
  if (k.lost) msg.printf("# Note: %lu samples were lost (sample buffer full).\n", (unsigned long)k.lost);
}

void pressEvent(const drive::Event &e) {
  if (!active) return;
  if (e.type == drive::EventType::PRESS_DONE) {
    // Seating to the die stop: every end without a detected stop (reserve travel used up, maximum force) means "not seated"
    const bool seated = !motorDieStopMode() || e.b == 1;
    finishPress(seated ? PRESS_OK : PRESS_NOT_SEATED, e.reason, e.a);
    if (motorDieStopMode() && seated && e.reason == drive::StopReason::FORCE) {
      msg.println(F("# Note: die stop detected, but the maximum force came before the press-on force ('mp fmax', 'mp stopforce')."));
    }
  } else {
    const PressStatus st = (e.reason == drive::StopReason::FORCE && e.b == 1) ? PRESS_APPROACH_FORCE : PRESS_ABORTED;
    finishPress(st, e.reason, e.a);
    if (e.b == 0) msg.println(F("#   The drive stands where it was aborted - relieve it with 'mot up <mm>'."));
  }
}
