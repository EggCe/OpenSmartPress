#include "motor.h"

#include <math.h>
#include "config.h"
#include "message.h"
#include "settings.h"
#include "adc.h"
#include "jobs.h"
#include "press.h"
#include "drivers/SensorGuard.h"

// Endpoint calibrated in this power cycle? (the position is unknown after a restart)
static bool endpointCurrent = false;

// Simulation without a motor: force model on core 1 (RAM only, off after power-on)
static bool simulation = false;
static SimSettings sim = {15.0f, 3.0f, 25000.0f, 35000.0f, 30.0f, 100.0f / 12.0f, 12.0f};

bool motorSimulation() { return simulation; }
const SimSettings &motorSimSettings() { return sim; }

static void simShow() {
  msg.printf("# Simulation %s:\n", simulation ? "ON" : "off");
  msg.printf("#  tool     %8.2f  mm virtual tool below the position at power-on\n", sim.toolMm);
  msg.printf("#  path     %8.2f  mm joining path (workpiece above the tool, max. %.1f mm)\n", sim.pathMm, PRESS_PATH_MAX_MM);
  msg.printf("#  fmin     %8.0f  g smallest peak force\n", sim.fminG);
  msg.printf("#  fmax     %8.0f  g largest peak force\n", sim.fmaxG);
  msg.printf("#  noise    %8.0f  g noise (+-)\n", sim.noiseG);
  msg.printf("#  crack    %8.1f  %% of the presses with a crack\n", sim.crackPercent);
  msg.printf("#  peak     %8.1f  %% insertion peak (share of the peak force)\n", sim.peakPercent);
}

void motorSimParameter(const char *name, const char *value) {
  if (!name || strcmp(name, "par") == 0) { simShow(); return; }
  if (!value) { msg.println(F("# Usage: sim <name> <value>   ('sim par' shows all)")); return; }
  if (drive::busy()) { msg.println(F("# Drive moving - change the simulation only afterwards ('x').")); return; }
  const float w = strtof(value, nullptr);
  bool ok = isfinite(w);
  const float oldTool = sim.toolMm;
  if      (strcmp(name, "tool") == 0) { ok = ok && w >= 1.0f && w <= 45.0f;          if (ok) sim.toolMm = w; }
  else if (strcmp(name, "path") == 0)      { ok = ok && w >= 0.1f && w <= PRESS_PATH_MAX_MM; if (ok) sim.pathMm = w; }
  else if (strcmp(name, "fmin") == 0)     { ok = ok && w >= 100.0f && w <= RATED_LOAD_G;   if (ok) sim.fminG = w; }
  else if (strcmp(name, "fmax") == 0)     { ok = ok && w >= 100.0f && w <= RATED_LOAD_G;   if (ok) sim.fmaxG = w; }
  else if (strcmp(name, "noise") == 0) { ok = ok && w >= 0.0f && w <= 2000.0f;        if (ok) sim.noiseG = w; }
  else if (strcmp(name, "crack") == 0)     { ok = ok && w >= 0.0f && w <= 100.0f;         if (ok) sim.crackPercent = w; }
  else if (strcmp(name, "peak") == 0)   { ok = ok && w >= 0.0f && w <= 50.0f;          if (ok) sim.peakPercent = w; }
  else { msg.printf("# Unknown simulation parameter '%s' ('sim par' shows all).\n", name); return; }
  if (!ok) { msg.printf("# Invalid value for '%s' ('sim par' shows the parameters).\n", name); return; }
  if (sim.fmaxG < sim.fminG) {                    // min/max swapped: set both to the new value
    if (strcmp(name, "fmin") == 0) sim.fmaxG = sim.fminG; else sim.fminG = sim.fmaxG;
  }
  if (simulation && sim.toolMm != oldTool) {
    endpointCurrent = false;                      // the world has changed
    msg.println(F("# Tool distance changed: virtual tool placed again - recalibrate the stroke."));
  }
  if (simulation) driveSend(drive::CommandType::PARAM, 0);
  msg.printf("# Simulation: %s = %s\n", name, value);
}

void motorSetSimulation(bool an) {
  if (an == simulation) {
    msg.println(simulation ? F("# Simulation is already on ('sim off' ends it).") : F("# Simulation is off ('sim on' starts it)."));
    return;
  }
  if (drive::busy()) { msg.println(F("# Drive moving - first 'x'.")); return; }
  if (an && mot.stepsPerMm <= 0.0f) {
    msg.println(F("# For the simulation first set the steps per mm, e.g. 'mp spmm 320'."));
    return;
  }
  simulation = an;
  endpointCurrent = false;                        // the world has changed: calibrate the stroke again
  driveSend(drive::CommandType::PARAM, 0);
  if (an) {
    msg.printf("# SIMULATION on: needs no motor, the force is calculated from the position.\n"
                "#   Virtual tool %.0f mm below the current position, workpiece %.0f mm high,\n"
                "#   random peak force per press %.1f-%.1f kg ('sim par'). Now calibrate the stroke, then press.\n",
                sim.toolMm, sim.pathMm, sim.fminG / 1000.0f, sim.fmaxG / 1000.0f);
  } else {
    msg.println(F("# Simulation off: the force comes from the load cell again. Recalibrate the stroke."));
  }
}

bool motorEndpointCurrent() {
  return endpointCurrent && mot.calValid;
}

double motorMaxForceG() {
  return (mot.maxForceG < RATED_LOAD_G) ? mot.maxForceG : RATED_LOAD_G;   // never above the rated load
}

float motorCompliance() {
  const float n = cfg.compliance1000 * 0.001f;
  return n <= COMPLIANCE_MAX_UM_N ? n : COMPLIANCE_MAX_UM_N;
}

bool motorDieStopMode() { return (cfg.setupFlags & OPTION_DIE_STOP) != 0; }

// Compliance compensation when seating: the frame (spindle, load cell, die) springs back under the seating
// force, by 0.65 mm at 2.6 µm/N and 250 N. During calibration calForceG acted at the endpoint, so the target
// is lowered by (force - calForceG) x compliance; core 1 recalculates this for every sample. In addition the
// die stop detection (drivers/DieStopGuard.h): if the force before the target rises about as steeply as
// on the frame, the press head sits on the die.
static void setCompensation(drive::Param &p) {
  p.compQ20 = 0;
  p.pressEndMax = mot.calEnd;
  p.pressBeyond = 0;
  p.pushCounts = 0;
  const double absFactor = fabs((double)cfg.factor);
  const double compliance = motorCompliance();
  if (!(compliance > 0.0) || !(absFactor > 0.0) || !(mot.stepsPerMm > 0.0f) || !mot.calValid) return;
  const double stepsPerCountNm = compliance * 1e-3 * mot.stepsPerMm * N_PER_GRAM / absFactor;   // steps per count
  const double q = stepsPerCountNm * 1048576.0;
  if (!(q >= 1.0) || q > 2.0e9) return;
  p.compQ20 = (int32_t)lround(q);
  p.compRef = (int32_t)lround(mot.calForceG * absFactor);
  const long extra = lround((double)(p.maxCounts - p.compRef) * stepsPerCountNm) + 1;
  if (extra > 0) p.pressEndMax = mot.calEnd + (int32_t)extra;
  if (motorDieStopMode()) {                       // seat until the die stop: the calculated end point is not the end
    p.pressBeyond = (int32_t)lroundf(DIE_STOP_RESERVE_MM * mot.stepsPerMm);
    p.pressEndMax += p.pressBeyond;
    p.pushCounts = (int32_t)lround(pres.stopForceG * absFactor);
  }
  p.blockLong = DieStopGuard::limitLong(stepsPerCountNm, mot.stepsPerMm);
}

// Parameters for core 1; force limits converted to counts with the current tare and factor
static drive::Param driveParam() {
  drive::Param p;
  p.stepsPerMm = mot.stepsPerMm;
  p.dirDown         = mot.dirDown;
  p.inverted    = mot.inverted;
  p.enaMode      = mot.enaMode;
  p.almMode      = mot.almMode;
  p.vSearchMmS      = mot.vSearchMmS;
  p.vJogMmS     = mot.vJogMmS;
  p.accMmS2       = mot.accMmS2;
  p.strokeMm         = mot.strokeMm;
  p.overSteps = mot.overSteps;
  p.calReturnSteps = (int32_t)lroundf(mot.calReturn100 * 0.01f * mot.stepsPerMm);
  const double absFactor = fabs((double)cfg.factor);
  p.tare          = (int32_t)lround(cfg.tare);
  p.sign    = (cfg.factor < 0.0f) ? -1 : 1;
  long k = lround(mot.contactG * absFactor);
  p.contactCounts = (int32_t)(k < 1 ? 1 : k);
  p.maxCounts     = (int32_t)lround(motorMaxForceG() * absFactor);
  // Press process: 0 = tool endpoint, end = calibrated actual endpoint
  p.pressApproach = -(int32_t)lroundf(pres.approachMm * mot.stepsPerMm);
  p.pressEnd    = mot.calEnd;
  p.vPressMmS     = pres.vPressMmS;
  p.vApproachMmS   = pres.vApproachMmS;
  p.vReturnMmS     = pres.vReturnMmS;
  p.holdMs        = pres.holdMs;
  setCompensation(p);
  p.simulation     = simulation ? 1 : 0;
  p.countsPerGram = (float)absFactor;
  p.simToolMm  = sim.toolMm;
  p.simHeightMm     = sim.pathMm;
  p.simFminG       = sim.fminG;
  p.simFmaxG       = sim.fmaxG;
  p.simNoiseG   = sim.noiseG;
  p.simCrackFraction  = sim.crackPercent / 100.0f;
  p.simPeak      = sim.peakPercent / 100.0f;
  return p;
}

int32_t motorPressEndMax() { return driveParam().pressEndMax; }

bool driveSend(drive::CommandType t, int32_t steps) {
  const uint32_t start = millis();
  while (!drive::send(t, steps, driveParam())) {
    if (millis() - start > 100) {
      msg.println(F("# ERROR: drive (core 1) does not accept a command."));
      return false;
    }
  }
  return true;
}

// Preconditions for every movement (force monitoring must be reliable)
static bool driveCheck() {
  if (mot.stepsPerMm <= 0.0f) {
    msg.println(F("# Drive not set up: first set 'mp spmm <steps per mm>'."));
    return false;
  }
  if (!adsOk || !ads.isContinuous()) {
    msg.println(F("# ADC not measuring - no movement without force monitoring ('init')."));
    return false;
  }
  if (!cfg.calibrated && !simulation) {               // the simulation calculates with the current factor
    msg.println(F("# Scale not calibrated - without a valid factor the force limits are unsafe ('k <g>' or 'f')."));
    return false;
  }
  if (ads.sampleRate() < 500.0f) {
    msg.println(F("# Data rate below 500 SPS - first set 'r 2000' for fast force monitoring."));
    return false;
  }
  if (jobRunning()) {
    msg.println(F("# A job is running (tare, calibration, noise test) - first wait or 'x'."));
    return false;
  }
  if (drive::busy()) {
    msg.println(F("# Drive still moving - stop with 'x'."));
    return false;
  }
  if (drive::status().alarm) {
    msg.println(F("# Driver reports an alarm (ALM) - first fix the cause."));
    return false;
  }
  // Remind once per power cycle: without ENA the emergency stop depends on the driver supply alone
  static bool enaHint = false;
  if (mot.enaMode == 0 && !simulation && !enaHint) {
    enaHint = true;
    msg.println(F("# Note: ENA not connected ('mp ena'). The STOP button is not an emergency stop - a"));
    msg.println(F("#   hard-wired emergency stop must cut the driver supply or ENA (README, drive)."));
  }
  return true;
}

static void driveCalibrate() {
  if (!driveCheck()) return;
  // The contact search moves down by up to 'mp stroke': with the wrong direction or wrong steps/mm the move would
  // go up without force monitoring, or much further than intended. Hence only after the check.
  if (!(cfg.setupFlags & SETUP_DRIVE_CHECKED) && !simulation) {
    msg.println(F("# Drive not checked yet: confirm direction and travel in the setup assistant (/setup)"));
    msg.println(F("#   or, after your own check, with 'setup drive ok' and 's'."));
    return;
  }
  msg.printf("# Endpoint calibration: slowly down (%.2f mm/s, max. %.1f mm) until the load changes by > %.0f g,\n",
              mot.vSearchMmS, mot.strokeMm, mot.contactG);
  msg.printf("#   then to contact + %ld steps or %.1f kg, then back. Abort: 'x' or STOP button.\n",
              (long)mot.overSteps, motorMaxForceG() / 1000.0);
  driveSend(drive::CommandType::CALIBRATE, 0);
}

void driveEvents() {
  drive::Event e;
  while (drive::getEvent(e)) {
    const double spmm = (mot.stepsPerMm > 0.0f) ? mot.stepsPerMm : 1.0;
    const double absFactor = fabs((double)cfg.factor);
    switch (e.type) {
      case drive::EventType::MOVE_DONE:
        msg.printf("# Drive: move finished (%s), position %.3f mm\n", drive::stopText(e.reason), e.a / spmm);
        break;

      case drive::EventType::CAL_DONE: {
        mot.calValid = 1;
        mot.calReason   = (e.reason == drive::StopReason::FORCE) ? 2 : 1;
        mot.calDepth   = e.a;
        mot.calEnd    = e.b;
        mot.calForceG  = (float)(e.c / absFactor);
        endpointCurrent = true;
        msg.println(F("# ============== Endpoint calibration finished =============="));
        msg.printf("# Tool endpoint (contact):     %.3f mm below the start position -> new zero point\n", e.a / spmm);
        msg.printf("# Actual endpoint:             +%ld steps (%.4f mm) after the contact, %.2f kg\n",
                    (long)e.b, e.b / spmm, mot.calForceG / 1000.0);
        msg.printf("# Ended by:                    %s\n",
                    mot.calReason == 2 ? "maximum force reached" : "overtravel (steps) reached");
        if (e.b > 0) {
          msg.printf("# Stiffness:                   %.2f kg/mm\n", (mot.calForceG / 1000.0) / (e.b / spmm));
        }
        if (mot.calReturn100 > 0) {
          const float r = fminf(mot.calReturn100 * 0.01f, mot.strokeMm);
          msg.printf("# Drive stands %.2f mm above the tool endpoint ('mp calreturn'). Save with 's'.\n", r);
        } else {
          msg.println(F("# Drive is back at the start position. Save with 's'."));
        }
        msg.println(F("# =========================================================="));
        break;
      }

      case drive::EventType::CAL_ERROR:
        msg.printf("# Endpoint calibration aborted: %s\n", drive::stopText(e.reason));
        if (e.reason == drive::StopReason::NO_CONTACT) {
          msg.printf("#   Within %.1f mm there was no load change above %.0f g. Check tool, travel and 'mp contact'.\n",
                      mot.strokeMm, mot.contactG);
        } else if (e.reason == drive::StopReason::FORCE) {
          msg.println(F("#   Maximum force already before the contact - check the tare. The drive is down: relieve it with 'mot up <mm>'."));
        }
        msg.println(F("#   The drive stands where it was aborted."));
        break;

      case drive::EventType::START_BUTTON:
        msg.println(F("# START button pressed."));
        pressStart("START button");           // calibration only via web/'mot cal'
        break;

      case drive::EventType::PRESS_DONE:
      case drive::EventType::PRESS_ERROR:
        pressEvent(e);
        break;

      case drive::EventType::SENSOR:
        if (e.a == SensorGuard::OK) {
          msg.println(F("# Sensor plausible again - downward moves possible again."));
        } else {
          msg.printf("# !!! SENSOR FAULT: reading %s (raw value %ld) - downward moves stopped and locked.\n",
                      e.a == SensorGuard::CLIPPED ? "clipped" : "frozen", (long)e.b);
          msg.println(F("#   Check load cell, wiring and bridge supply. Relieving with 'mot up <mm>' remains possible."));
        }
        break;

      case drive::EventType::ALARM:
        msg.println(F("# !!! Alarm from the stepper driver (ALM) - move stopped. Check the cause (following error, overcurrent)."));
        break;

      default:
        break;
    }
  }
}

static void motorStatus() {
  const drive::Status s = drive::status();
  const double spmm = (mot.stepsPerMm > 0.0f) ? mot.stepsPerMm : 1.0;
  const double absFactor = fabs((double)cfg.factor);
  msg.println(F("# ---------------- Drive ----------------"));
  msg.printf("# State:          %s%s\n", drive::stateText(s.state), s.alarm ? ", ALARM from the driver" : "");
  if (mot.stepsPerMm > 0.0f) {
    msg.printf("# Position:       %.4f mm (%ld steps) %s\n", s.position / spmm, (long)s.position,
                s.referenced ? "from the tool endpoint" : "relative, not calibrated yet");
  } else {
    msg.println(F("# Position:       - (not set up: 'mp spmm')"));
  }
  msg.printf("# Load:           %.2f kg (mean of 4 values)\n", s.loadCounts / absFactor / 1000.0);
  msg.printf("# Last stop:      %s\n", drive::stopText(s.lastStop));
  if (s.sensor != SensorGuard::OK) {
    msg.printf("# SENSOR FAULT:   reading %s - no downward move possible\n",
                s.sensor == SensorGuard::CLIPPED ? "clipped" : "frozen");
  }
  if (mot.enaMode) msg.printf("# Motor current:  %s\n", s.enaOn ? "on" : "off ('mot on')");
  if (mot.calValid) {
    msg.printf("# Calibration:    contact %.3f mm below the start, endpoint +%ld steps at %.2f kg (%s)\n",
                mot.calDepth / spmm, (long)mot.calEnd, mot.calForceG / 1000.0,
                mot.calReason == 2 ? "maximum force" : "steps");
  } else {
    msg.println(F("# Calibration:    none yet ('mot cal')"));
  }
  if (simulation) msg.println(F("# SIMULATION active: force is calculated ('sim off' ends it)."));
  msg.println(F("# Parameters with 'mp', commands with 'h'."));
}

void motorCommand(const char *a1, const char *a2) {
  if (!a1 || strcmp(a1, "status") == 0) { motorStatus(); return; }
  if (strcmp(a1, "stop") == 0 || strcmp(a1, "x") == 0) { drive::stop(); msg.println(F("# Drive: STOP.")); return; }
  if (strcmp(a1, "cal") == 0) { driveCalibrate(); return; }
  if (strcmp(a1, "on") == 0 || strcmp(a1, "off") == 0) {
    if (mot.enaMode == 0) { msg.println(F("# ENA not used ('mp ena 1' or 'mp ena 2')."));  return; }
    if (drive::busy()) { msg.println(F("# Drive moving - first 'x'.")); return; }
    const bool on = strcmp(a1, "on") == 0;
    if (driveSend(on ? drive::CommandType::ENA_ON : drive::CommandType::ENA_OFF, 0))
      msg.println(on ? F("# Motor current on.") : F("# Motor current off (motor turns freely)."));
    return;
  }
  if (strcmp(a1, "zero") == 0) {
    if (drive::busy()) { msg.println(F("# Drive moving - first 'x'.")); return; }
    if (driveSend(drive::CommandType::ZERO, 0)) {
      endpointCurrent = false;                  // the reference to the calibrated endpoint is lost
      msg.println(F("# The current position is now 0. Recalibrate the stroke before pressing."));
    }
    return;
  }
  const bool down = strcmp(a1, "down") == 0, up = strcmp(a1, "up") == 0, stepMove = strcmp(a1, "s") == 0;
  if (down || up || stepMove) {
    const float w = a2 ? strtof(a2, nullptr) : 0.0f;
    int32_t steps;
    if (stepMove) {
      steps = (int32_t)lroundf(w);                 // steps, + = down
    } else {
      if (!(w > 0.0f) || w > mot.strokeMm) { msg.printf("# Usage: mot %s <mm>  (0 < mm <= %.1f)\n", a1, mot.strokeMm); return; }
      steps = (int32_t)lroundf(w * mot.stepsPerMm) * (down ? 1 : -1);
    }
    if (steps == 0) { msg.println(F("# Travel is 0 steps.")); return; }
    if (!driveCheck()) return;
    msg.printf("# Drive: %s %.3f mm (%ld steps) at %.2f mm/s\n", steps > 0 ? "down" : "up",
                fabs(steps / (double)mot.stepsPerMm), (long)labs(steps), mot.vJogMmS);
    driveSend(drive::CommandType::MOVE, steps);
    return;
  }
  msg.println(F("# Usage: mot [status|cal|stop|down <mm>|up <mm>|s <steps>|zero|on|off]"));
}

void motorParameter(const char *name, const char *value) {
  if (!name) {
    msg.println(F("# ---------------- Drive parameters ('mp <name> <value>', then 's') ----------------"));
    msg.printf("#  spmm      %10.3f  steps per mm (microsteps x gear ratio / spindle pitch), 0 = locked\n", mot.stepsPerMm);
    msg.printf("#  dir       %10u  DIR level for 'down' (clockwise); wrong direction -> switch it\n", mot.dirDown);
    msg.printf("#  inv       %10u  1 = PUL/DIR/ENA inverted (pin LOW = opto on; control board: 0)\n", mot.inverted);
    msg.printf("#  ena       %10u  0 = ENA unused, 1 = opto on switches the motor off, 2 = opto on switches the motor on\n", mot.enaMode);
    msg.printf("#  alm       %10u  0 = alarm input off, 1 = alarm at LOW, 2 = alarm at HIGH\n", mot.almMode);
    msg.printf("#  vsearch   %10.3f  mm/s contact search and overtravel\n", mot.vSearchMmS);
    msg.printf("#  vjog      %10.3f  mm/s jog and return\n", mot.vJogMmS);
    msg.printf("#  acc       %10.1f  mm/s^2 acceleration\n", mot.accMmS2);
    msg.printf("#  stroke    %10.1f  mm maximum search travel (usable stroke)\n", mot.strokeMm);
    msg.printf("#  over      %10ld  steps of overtravel after the contact\n", (long)mot.overSteps);
    msg.printf("#  calreturn %10.2f  mm above the tool endpoint after calibrating (0 = to the start position, max. stroke)\n",
                mot.calReturn100 * 0.01f);
    msg.printf("#  contact   %10.0f  g load change that counts as contact\n", mot.contactG);
    msg.printf("#  fmax      %10.0f  g maximum force, a downward move stops at once (effective: %.0f g)\n", mot.maxForceG, motorMaxForceG());
    msg.printf("#  approach  %10.2f  mm above the tool endpoint: rapid down to here, then press speed (max. %.1f)\n",
                pres.approachMm, PRESS_PATH_MAX_MM);
    msg.printf("#  vpress    %10.3f  mm/s press speed\n", pres.vPressMmS);
    msg.printf("#  hold      %10lu  ms hold time at the endpoint\n", (unsigned long)pres.holdMs);
    msg.printf("#  compl     %10.3f  um/N compliance compensation when seating (stiffness check, 0 = off, max. %.0f)\n",
                motorCompliance(), COMPLIANCE_MAX_UM_N);
    msg.printf("#  diestop   %10u  1 = seat until the die stop is detected (needs compl), 0 = to the end point\n",
                motorDieStopMode() ? 1u : 0u);
    msg.printf("#  stopforce %10u  g press on by this force after the detected die stop (only with diestop 1)\n",
                (unsigned)pres.stopForceG);
    msg.printf("#  vapproach %10.2f  mm/s pressing: approach down to the approach point\n", pres.vApproachMmS);
    msg.printf("#  vreturn   %10.2f  mm/s pressing: return\n", pres.vReturnMmS);
    if (mot.stepsPerMm > 0.0f) {
      msg.printf("# Step frequency: search %.0f Hz, jog %.0f Hz (allowed 16..20000 Hz)\n",
                  mot.vSearchMmS * mot.stepsPerMm, mot.vJogMmS * mot.stepsPerMm);
    }
    return;
  }
  if (drive::busy()) { msg.println(F("# Drive moving - change parameters only afterwards ('x')."));  return; }
  if (!value) { msg.println(F("# Usage: mp <name> <value>   ('mp' shows all parameters)")); return; }
  const float w = strtof(value, nullptr);
  bool ok = isfinite(w);
  const float oldSpmm = mot.stepsPerMm;
  const uint8_t oldDir = mot.dirDown, oldInv = mot.inverted;
  if      (strcmp(name, "spmm") == 0)    { ok = ok && w >= 0.0f && w <= 100000.0f; if (ok) mot.stepsPerMm = w; }
  else if (strcmp(name, "dir") == 0)     { ok = ok && (w == 0.0f || w == 1.0f);   if (ok) mot.dirDown = (uint8_t)w; }
  else if (strcmp(name, "inv") == 0)     { ok = ok && (w == 0.0f || w == 1.0f);   if (ok) mot.inverted = (uint8_t)w; }
  else if (strcmp(name, "ena") == 0)     { ok = ok && w >= 0.0f && w <= 2.0f && w == floorf(w); if (ok) mot.enaMode = (uint8_t)w; }
  else if (strcmp(name, "alm") == 0)     { ok = ok && w >= 0.0f && w <= 2.0f && w == floorf(w); if (ok) mot.almMode = (uint8_t)w; }
  else if (strcmp(name, "vsearch") == 0)   { ok = ok && w >= 0.01f && w <= 20.0f;   if (ok) mot.vSearchMmS = w; }
  else if (strcmp(name, "vjog") == 0)  { ok = ok && w >= 0.1f && w <= 50.0f;    if (ok) mot.vJogMmS = w; }
  else if (strcmp(name, "acc") == 0)     { ok = ok && w >= 1.0f && w <= 1000.0f;  if (ok) mot.accMmS2 = w; }
  else if (strcmp(name, "stroke") == 0)     { ok = ok && w >= 1.0f && w <= 45.0f;    if (ok) mot.strokeMm = w; }
  else if (strcmp(name, "calreturn") == 0) { ok = ok && w >= 0.0f && w <= CAL_RETURN_MAX_MM; if (ok) mot.calReturn100 = (uint16_t)lroundf(w * 100.0f); }
  else if (strcmp(name, "over") == 0)   { ok = ok && w >= 0.0f && w <= 10000.0f; if (ok) mot.overSteps = (int32_t)lroundf(w); }
  else if (strcmp(name, "contact") == 0) { ok = ok && w >= 5.0f && w <= 5000.0f;  if (ok) mot.contactG = w; }
  else if (strcmp(name, "fmax") == 0)    { ok = ok && w >= 100.0f && w <= RATED_LOAD_G; if (ok) mot.maxForceG = w; }
  else if (strcmp(name, "approach") == 0) { ok = ok && w >= 0.0f && w <= PRESS_PATH_MAX_MM; if (ok) pres.approachMm = w; }
  else if (strcmp(name, "vpress") == 0)  { ok = ok && w >= 0.01f && w <= 20.0f;   if (ok) pres.vPressMmS = w; }
  else if (strcmp(name, "hold") == 0)    { ok = ok && w >= 0.0f && w <= 60000.0f; if (ok) pres.holdMs = (uint16_t)lroundf(w); }
  else if (strcmp(name, "vapproach") == 0) { ok = ok && w >= PRESS_V_MIN_MMS && w <= PRESS_V_MAX_MMS; if (ok) pres.vApproachMmS = w; }
  else if (strcmp(name, "compl") == 0)   { ok = ok && w >= 0.0f && w <= COMPLIANCE_MAX_UM_N; if (ok) cfg.compliance1000 = (uint16_t)lroundf(w * 1000.0f); }
  else if (strcmp(name, "stopforce") == 0) { ok = ok && w >= 0.0f && w <= RATED_LOAD_G; if (ok) pres.stopForceG = (uint16_t)lroundf(w); }
  else if (strcmp(name, "diestop") == 0) {
    ok = ok && (w == 0.0f || w == 1.0f);
    if (ok) cfg.setupFlags = (uint8_t)(w == 1.0f ? cfg.setupFlags | OPTION_DIE_STOP : cfg.setupFlags & ~OPTION_DIE_STOP);
  }
  else if (strcmp(name, "vreturn") == 0)  { ok = ok && w >= PRESS_V_MIN_MMS && w <= PRESS_V_MAX_MMS; if (ok) pres.vReturnMmS = w; }
  else { msg.printf("# Unknown parameter '%s' ('mp' shows all).\n", name); return; }
  if (!ok) { msg.printf("# Invalid value for '%s' ('mp' shows the parameters).\n", name); return; }
  if (strcmp(name, "stroke") == 0 || strcmp(name, "spmm") == 0) {   // the old result no longer fits
    mot.calValid = 0;
    endpointCurrent = false;
  }
  if ((cfg.setupFlags & SETUP_DRIVE_CHECKED) &&
      (mot.stepsPerMm != oldSpmm || mot.dirDown != oldDir || mot.inverted != oldInv)) {
    cfg.setupFlags &= (uint8_t)~SETUP_DRIVE_CHECKED;          // direction/travel no longer count as checked
    msg.println(F("# Direction or steps/mm changed: first check the drive again (setup, 'setup drive ok')."));
  }
  driveSend(drive::CommandType::PARAM, 0);
  msg.printf("# %s = %s (save with 's')\n", name, value);
  if (mot.stepsPerMm > 0.0f) {
    const float fs = mot.vSearchMmS * mot.stepsPerMm, ff = mot.vJogMmS * mot.stepsPerMm;
    if (fs < 16.0f) msg.printf("# Note: the search speed gives only %.1f Hz, 16 Hz are used.\n", fs);
    if (ff > 20000.0f) msg.printf("# Note: the jog speed gives %.0f Hz, limited to 20000 Hz.\n", ff);
  }
}
