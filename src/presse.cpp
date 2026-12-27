#include "presse.h"

#include <math.h>
#include "konfig.h"
#include "meldung.h"
#include "einstellungen.h"
#include "adc.h"
#include "auftraege.h"
#include "motor.h"
#include "statistik.h"

static constexpr uint8_t END_N = 64;            // Proben für End- und Haltekraft (max.)

// ----- Ablauf -----
static bool     active = false;
static uint32_t startMs = 0;
static uint32_t liveId = 0;
static float    absFactor = 1.0f;                       // |Faktor| beim Start
static float    spmm = 1.0f;
static int32_t  startStep = 0;                // Beginn des Pressens (Schritte)
static uint32_t sectionSteps = 1;           // Schritte je Punkt
static uint16_t sections = 1;
static uint32_t lostStart = 0;

// ----- Kurve -----
static PressPoint points[PRESS_POINTS_MAX];
static uint16_t   pointCount = 0;               // fertige Punkte (inkl. leerer)
static int32_t    curIndex = -1;                 // Abschnitt, der gerade gesammelt wird
static double     curSum = 0.0;
static uint32_t   curN = 0;
static uint32_t   curTms = 0;

// ----- Kennwerte -----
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

// ----- Rohdaten für den Browser -----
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
// Voraussetzungen
// ===========================================================================
bool pressReady(char *reason, size_t n) {
  const drive::Status s = drive::status();
  const char *g = nullptr;
  if (!adsOk || !ads.isContinuous())             g = "ADC misst nicht ('init')";
  else if (ads.sampleRate() < 500.0f)            g = "Datenrate unter 500 SPS ('r 2000')";
  else if (!cfg.calibrated && !motorSimulation()) g = "Waage nicht kalibriert ('k <g>')";
  else if (mot.stepsPerMm <= 0.0f)            g = "Antrieb nicht eingerichtet ('mp spmm')";
  else if (!(cfg.setupFlags & SETUP_DRIVE_CHECKED) && !motorSimulation()) g = "Antrieb nicht geprueft (Einrichtung)";
  else if (!motorEndpointCurrent() || !s.referenced) g = "Hub nicht kalibriert (nach jedem Einschalten noetig)";
  else if (!batchActive())                      g = "keine Sitzung aktiv";
  else if (!storageEnoughForPress())          g = "Speicher voll - Sitzungen exportieren und loeschen";
  else if (jobRunning())                      g = "Auftrag laeuft (Tara, Kalibrierung, Rauschtest)";
  else if (active || drive::busy())     g = "Antrieb faehrt";
  else if (s.alarm)                              g = "Treiber meldet Alarm";
  else if (s.sensor)                             g = "Sensorfehler (Messwert uebersteuert/eingefroren)";
  else if (s.position >= mot.calEnd)            g = "Antrieb steht nicht ueber dem Endpunkt ('mot auf <mm>')";
  if (g && reason) snprintf(reason, n, "%s", g);
  return g == nullptr;
}

// ===========================================================================
// Start
// ===========================================================================
bool pressStart(const char *source) {
  char reason[80];
  if (!pressReady(reason, sizeof(reason))) {
    msg.printf("# Pressen nicht moeglich: %s.\n", reason);
    return false;
  }
  const drive::Status s = drive::status();
  spmm = mot.stepsPerMm;
  absFactor = fabsf(cfg.factor);
  contactN = mot.contactG * N_PER_GRAM;

  // Pressbereich wie auf Kern 1: ab Anfahrpunkt bzw. ab der aktuellen Position
  const int32_t approach = -(int32_t)lroundf(pres.approachMm * spmm);
  startStep = (s.position < approach && approach < mot.calEnd) ? approach : s.position;
  // Mit Nachgiebigkeitsausgleich fährt Kern 1 bis zu motorPressEndMax() (bei Maximalkraft)
  const uint32_t travel = (uint32_t)(motorPressEndMax() - startStep);
  sectionSteps = (travel + PRESS_POINTS_MAX - 1) / PRESS_POINTS_MAX;
  if (sectionSteps < 1) sectionSteps = 1;
  sections = (uint16_t)((travel + sectionSteps - 1) / sectionSteps);
  if (sections < 1) sections = 1;

  // Puffer leeren und Kennwerte zurücksetzen
  drive::PressSample p;
  while (drive::getRecorded(p)) { }
  lostStart = drive::recordingLost();
  pointCount = 0; curIndex = -1; curSum = 0.0; curN = 0;
  firstSample = true; contact = false; wf.reset();
  fMaxTotal = -1e9f; workNmm = 0.0; endN = endI = holdN = holdI = 0; samples = 0;
  meanN = (uint8_t)constrain(lroundf(ads.sampleRate() * 0.01f), 1L, (long)END_N);   // ca. 10 ms
  rawId++; rawCount = 0; rawNr = 0; rawBatch = 0; rawSps = ads.sampleRate();

  if (!driveSend(drive::CommandType::PRESS, 0)) return false;
  active = true;
  startMs = millis();
  liveId++;
  msg.printf("# Pressung %lu gestartet (%s): bis %.3f mm%s mit %.2f mm/s%s%s.\n",
              (unsigned long)(batchActiveCount() + 1), source, mot.calEnd / spmm,
              motorCompliance() > 0.0f ? " + Nachgiebigkeitsausgleich" : "", pres.vPressMmS,
              startStep > s.position ? ", davor Eilgang" : "", motorSimulation() ? " - SIMULATION" : "");
  return true;
}

// ===========================================================================
// Proben verarbeiten
// ===========================================================================
static void finishSection() {
  if (curIndex < 0) return;
  while (pointCount < (uint16_t)curIndex && pointCount < PRESS_POINTS_MAX) {   // übersprungene Abschnitte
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

// Probe kompakt in den Rohdatenpuffer (der Browser holt ihn über /presse/roh ab)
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
  const float f = (float)p.load / absFactor * N_PER_GRAM;   // Kraft in N
  samples++;
  if (firstSample) { firstSample = false; t0Us = p.tMicros; lastStep = p.position; }

  if (f > fMaxTotal) { fMaxTotal = f; fMaxStep = p.position; }

  if (p.phase == drive::PHASE_HOLDING) {
    hold[holdI] = f; holdI = (uint8_t)((holdI + 1) % meanN); if (holdN < meanN) holdN++;
    return;
  }

  // ----- Drücken -----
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

  // Wegabschnitt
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
// Ende: Kennwerte, Meldung, Speichern
// ===========================================================================
static float mean(const float *v, uint8_t n) {
  if (n == 0) return 0.0f;
  double s = 0;
  for (uint8_t i = 0; i < n; i++) s += v[i];
  return (float)(s / n);
}

static void finishPress(PressStatus status, drive::StopReason reason, int32_t endStep) {
  drive::PressSample p;
  while (drive::getRecorded(p)) processSample(p);   // Rest aus dem Puffer
  finishSection();
  active = false;
  liveId++;

  // Sofort abgelehnt (z. B. Alarm) und nichts gemessen: nicht als Pressung speichern
  if (samples == 0 && status == PRESS_ABORTED) {
    msg.printf("# Pressung nicht gestartet: %s\n", drive::stopText(reason));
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
  if (status == PRESS_OK) {
    msg.printf("# Pressung %lu: Fmax %.1f N bei %.3f mm, Fend %.1f N, Kontakt %s, Tiefe %.3f mm, "
                "Arbeit %.3f J, %.2f s (%s)\n", nr, k.fmaxN, k.fmaxMm, k.fendN,
                contact ? String(k.contactMm, 3).c_str() : "-", k.depthMm, k.workJ, k.pressTimeS,
                drive::stopText(reason));
  } else {
    msg.printf("# Pressung %lu ABGEBROCHEN: %s%s\n", nr, drive::stopText(reason),
                status == PRESS_APPROACH_FORCE ? " schon im Eilgang - Anfahrpunkt ('mp anfahrt') hoeher setzen" : "");
  }
  if (k.lost) msg.printf("# Hinweis: %lu Proben gingen verloren (Probenpuffer voll).\n", (unsigned long)k.lost);
}

void pressEvent(const drive::Event &e) {
  if (!active) return;
  if (e.type == drive::EventType::PRESS_DONE) {
    finishPress(PRESS_OK, e.reason, e.a);
  } else {
    const PressStatus st = (e.reason == drive::StopReason::FORCE && e.b == 1) ? PRESS_APPROACH_FORCE : PRESS_ABORTED;
    finishPress(st, e.reason, e.a);
    if (e.b == 0) msg.println(F("#   Der Antrieb steht an der Abbruchstelle - mit 'mot auf <mm>' entlasten."));
  }
}
