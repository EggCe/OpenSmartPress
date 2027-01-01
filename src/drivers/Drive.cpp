/*
 * Drive.cpp - see Drive.h
 *
 * Step generation: PWM channel on the PUL pin, fixed clock 1 µs, pulse width 5 µs.
 *   The RP2350 takes over the period (TOP) only at the end of a period, so there are
 *   no truncated pulses while accelerating. Every period begins with the pulse;
 *   counting happens at its start (enable or PWM wrap interrupt).
 *
 * All functions here run on core 1. Core 0 only gets in through the mailbox
 * (send/stop) and the event queue.
 */
#include "Drive.h"
#include "DieStopGuard.h"
#include "LoadFilter.h"
#include "SensorGuard.h"
#include <hardware/pwm.h>
#include <hardware/gpio.h>
#include <hardware/irq.h>
#include <hardware/clocks.h>
#include <hardware/sync.h>
#include <hardware/timer.h>
#include <hardware/structs/pwm.h>
#include <hardware/structs/iobank0.h>

namespace drive {

static const uint16_t PULSE_TICKS          = 5;       // 5 µs pulse width (driver: >= 2.5 µs)
static const uint32_t DIR_SETUP_US      = 20;      // set DIR this long before the first pulse
static const float    F_MIN_HZ            = 16.0f;   // TOP max. 65535 at 1 µs
static const float    F_MAX_HZ            = 20000.0f;
static const uint32_t SAMPLE_TIMEOUT_US = 20000;   // no movement without samples
static const uint32_t RAMP_US            = 1000;    // update the ramp 1000x per second
static const uint32_t DEBOUNCE_MS         = 50;

// ---------------------------------------------------------------------------
// State (core 1)
// ---------------------------------------------------------------------------
static uint8_t pPulse, pDir, pEna, pAlm, pStart, pStop;
static uint    slice = 0, channel = 0;
static bool    initOk = false;

static Param P;                                  // current parameters

// Movement (shared with interrupts)
static volatile bool    running = false;
static volatile int32_t pos = 0;
static volatile int32_t target = 0;
static volatile int32_t direction = 1;            // +1 down, -1 up
static volatile StopReason   stopReason = StopReason::NONE;
static volatile StopReason   lastStop = StopReason::NONE;

// Ramp (loop1 only)
static float    vNow = 0.0f, vMax = 0.0f, vStart = 0.0f, acc = 100.0f;   // steps/s, steps/s²
static uint32_t lastRampUs = 0;

// Force (from the ADC interrupt)
static LoadFilter        loadFilter;                             // mean over 4 values and slow mean (reference for the contact)
static volatile int32_t  loadMean = 0;         // load above tare, mean over 4 values
static volatile bool     contactArmed = false;
static volatile int32_t  contactReference = 0;
static volatile uint32_t lastSampleUs = 0;
static volatile bool     samplesSeen = false;

// Sensor fault (from the ADC interrupt), reported to core 0 from loop1
static SensorGuard    sensor;                 // used in the ADC interrupt only
static volatile uint8_t  sensorKind = SensorGuard::OK;   // 0 = fine (simulation: always 0)
static volatile int32_t  sensorRaw = 0;          // last raw value (for the message)
static uint8_t           sensorReported = SensorGuard::OK;
static uint32_t          sensorOkMs = 0;

// Sequence
static volatile State state = State::READY;
static int32_t startPos = 0, contactPos = 0, endPos = 0, endLoad = 0;
static StopReason   overReason = StopReason::NONE;
static bool          pressStop = false;                           // die stop detected at the end of pressing
static StopReason    pressReason = StopReason::NONE;          // end of pressing: TARGET or FORCE
static int32_t  pressEndPos = 0;
static uint32_t holdStartMs = 0;
static bool     pressErrorAfterReturn = false;      // force during the approach: report as an error after the return
static volatile bool referenced = false;
static volatile bool alarmActive = false;
static volatile bool enaOn = false;

// Buttons
static bool     startOld = false;
static uint32_t startChangeMs = 0;
static bool     startDebounced = false;

// Mailbox core 0 -> core 1
static Param              cmdParam;
static int32_t            cmdSteps = 0;
static volatile CommandType cmdType = CommandType::NONE;
static volatile bool      stopRequest = false;

// Recording of the press process core 1 -> core 0 (one producer in the ADC interrupt, one consumer)
static const uint32_t     SAMPLES_N = 8192;               // power of two, approx. 4 s at 2000 SPS (96 KB)
static PressSample              samples[SAMPLES_N];
static volatile uint32_t  sampleHead = 0, sampleTail = 0;
static volatile uint32_t  samplesLost = 0;
static volatile uint8_t   recordPhase = 0;         // 0 = off, otherwise PHASE_*

// Compliance compensation and die stop detection while pressing (used in the ADC interrupt only,
// reset in pressDown() before the move starts)
static volatile bool      compActive = false;
static DieStopGuard   dieStop;

// Simulation (core 1; the model is read in the ADC interrupt)
static const float SIM_TOOL_G_PER_MM = 50000.0f;   // stiffness of the virtual tool (approx. 490 N/mm as on the real frame)
static float simToolPerStep = 0.0f;               // the same in g per step
static int32_t     simTool = 0;                      // position of the upper edge of the tool (steps)
static int32_t     simTop = 0;                          // upper edge of the workpiece
static float       simInvPath = 1.0f;                     // 1 / (simTool - simTop)
static float       simFpeak = 0.0f;                    // peak force of this press (g)
static volatile bool simPart = false;
static float       simCrackX = 2.0f;                      // position of a simulated crack (0..1, > 1 = no crack)
static uint32_t    simRandom = 1;

// Events core 1 -> core 0 (one producer, one consumer)
static const uint32_t     EVENT_N = 8;
static Event           events[EVENT_N];
static volatile uint32_t  eventHead = 0, eventTail = 0;

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------
static void report(EventType t, StopReason g, int32_t a = 0, int32_t b = 0, int32_t c = 0) {
  const uint32_t k = eventHead;
  if (k - eventTail >= EVENT_N) return;            // full: discard
  Event &e = events[k % EVENT_N];
  e.type = t; e.reason = g; e.a = a; e.b = b; e.c = c;
  __dmb();
  eventHead = k + 1;
}

// Are samples still coming in? Read the timestamp first, then the clock: the other way round the
// ADC interrupt can set a newer timestamp in between, the difference becomes negative and
// wraps (unsigned) -> false stop "no samples".
static inline bool samplesStale() {
  if (!samplesSeen) return true;
  const uint32_t t = lastSampleUs;
  return (int32_t)(time_us_32() - t) > (int32_t)SAMPLE_TIMEOUT_US;
}

// logical level -> pin (reversed for inverted wiring)
static inline void setOutput(uint8_t pin, bool logical) {
  gpio_put(pin, logical != (P.inverted != 0));
}

// Like gpio_set_outover(), but without a function call into flash (used from interrupts in RAM
// and by emergencyStop() on core 0; only through the atomic XOR alias)
static inline __attribute__((always_inline)) void pulseIdleLevel() {
  const uint32_t overrideBits = P.inverted ? GPIO_OVERRIDE_HIGH : GPIO_OVERRIDE_LOW;
  hw_write_masked(&io_bank0_hw->io[pPulse].ctrl, overrideBits << IO_BANK0_GPIO0_CTRL_OUTOVER_LSB,
                  IO_BANK0_GPIO0_CTRL_OUTOVER_BITS);
}

// ENA output: mode 1 = optocoupler on switches the motor OFF (usual logic), 2 = switches it ON
static void applyEna() {
  if (P.enaMode == 0) {
    gpio_set_dir(pEna, GPIO_IN);                         // not connected: high impedance
    return;
  }
  gpio_set_dir(pEna, GPIO_OUT);
  const bool optoOn = (P.enaMode == 1) ? !enaOn : enaOn;
  setOutput(pEna, optoOn);
}

// ----- Simulation -----
static inline __attribute__((always_inline)) float simRandomF() {                       // xorshift32, 0..1
  simRandom ^= simRandom << 13;
  simRandom ^= simRandom >> 17;
  simRandom ^= simRandom << 5;
  return (simRandom >> 8) * (1.0f / 16777216.0f);
}

// Simulated load in counts above tare (from the ADC interrupt)
static int32_t __not_in_flash_func(simLoad)() {
  const int32_t p = pos;
  float g = 0.0f;
  if (simPart && p > simTop) {
    // The workpiece is pressed in up to the upper edge of the tool: steep rise, then flatter
    float x = (float)(p - simTop) * simInvPath;
    if (x > 1.0f) x = 1.0f;
    const float r = 1.0f - x;
    float s = 0.35f * x + 0.65f * (1.0f - r * r);
    // Insertion peak at the chamfer (at 8 % of the path, smooth bump)
    const float b = (x - 0.08f) * (1.0f / 0.06f);
    if (b > -1.0f && b < 1.0f) { const float q = 1.0f - b * b; s += P.simPeak * q * q; }
    // small, smooth friction ripple (triangle, period 64 steps), 0 at the end
    const float triangle = 1.0f - (float)abs((int)(p & 63) - 32) * (1.0f / 16.0f);
    s += 0.004f * r * triangle;
    // simulated crack: the force drops suddenly by 15 % and then recovers
    if (x > simCrackX) s *= 1.0f - 0.15f / (1.0f + 80.0f * (x - simCrackX));
    g += simFpeak * s;
  }
  if (p > simTool) g += simToolPerStep * (float)(p - simTool);
  g += P.simNoiseG * (simRandomF() + simRandomF() - 1.0f);
  const float c = g * P.countsPerGram;
  return (int32_t)(c >= 0.0f ? c + 0.5f : c - 0.5f);          // rounded, without lroundf() from flash
}

// New virtual workpiece with a slightly different height and random peak force
static void simInsertPart() {
  float height = P.simHeightMm * P.stepsPerMm * (0.97f + 0.06f * simRandomF());
  // never beyond the approach point, otherwise the rapid move already hits the workpiece
  if (P.pressApproach < 0 && height > -0.98f * (float)P.pressApproach) height = -0.98f * (float)P.pressApproach;
  float fmax = P.simFmaxG - 1000.0f;                     // room for tool contact (approx. 16 steps) and noise
  if (fmax < P.simFminG) fmax = P.simFminG;
  const float fpeak = P.simFminG + (fmax - P.simFminG) * simRandomF();
  // a fraction simCrackFraction of the presses gets a crack between 30 and 80 % of the path
  const float crack = (simRandomF() < P.simCrackFraction) ? 0.3f + 0.5f * simRandomF() : 2.0f;
  const uint32_t irq = save_and_disable_interrupts();
  simCrackX = crack;
  simTop = simTool - (int32_t)lroundf(height < 1.0f ? 1.0f : height);
  simInvPath = 1.0f / (float)(simTool - simTop);
  simFpeak = fpeak;
  simPart = true;
  restore_interrupts(irq);
}

// Take over parameters (only while idle)
static void applyParameters(const Param &newVal) {
  // Simulation switched on or tool distance changed: place the virtual tool again
  const bool simStart = newVal.simulation && (!P.simulation || newVal.simToolMm != P.simToolMm);
  const uint32_t irq = save_and_disable_interrupts();    // the ISR reads tare/maxCounts
  if (simStart) {                                        // virtual tool below the current position
    simTool = pos + (int32_t)lroundf(newVal.simToolMm * newVal.stepsPerMm);
    simPart = false;
    simRandom = time_us_32() | 1u;
  }
  // Convert the load filter to the new reference: the contact search starts right after the parameters are taken over
  if (newVal.simulation != P.simulation) loadFilter.set(newVal.simulation ? 0 : (sensorRaw - newVal.tare) * newVal.sign);
  else if (!newVal.simulation && samplesSeen) loadFilter.changeReference(P.tare, P.sign, newVal.tare, newVal.sign);
  loadMean = loadFilter.mean();
  simToolPerStep = newVal.stepsPerMm > 0.0f ? SIM_TOOL_G_PER_MM / newVal.stepsPerMm : 0.0f;
  P = newVal;
  restore_interrupts(irq);
  if (!initOk) return;
  pwm_set_output_polarity(slice, channel == PWM_CHAN_A && P.inverted, channel == PWM_CHAN_B && P.inverted);
  pulseIdleLevel();
  setOutput(pDir, P.dirDown);
  applyEna();
  if (P.almMode != 0) gpio_pull_up(pAlm);
}

static void setFrequency(float f) {
  if (f < F_MIN_HZ) f = F_MIN_HZ;
  if (f > F_MAX_HZ) f = F_MAX_HZ;
  uint32_t top = (uint32_t)(1.0e6f / f + 0.5f);          // ticks per period (1 µs)
  if (top < (uint32_t)PULSE_TICKS + 3u) top = PULSE_TICKS + 3u;
  if (top > 65536u) top = 65536u;
  pwm_set_wrap(slice, (uint16_t)(top - 1u));             // takes effect at the end of the period
}

// Halt immediately. Callable from loop1, PWM and ADC interrupt (all core 1).
static void __not_in_flash_func(halt)(StopReason s) {
  const uint32_t irq = save_and_disable_interrupts();
  if (running) {
    // If a pulse is in progress, finish it (max. 5 µs) so that the driver counts it reliably
    const uint32_t t0 = time_us_32();
    while (pwm_get_counter(slice) < PULSE_TICKS && time_us_32() - t0 < 10) { }
    pulseIdleLevel();                                     // from now on no more pulses on the pin
    hw_clear_bits(&pwm_hw->slice[slice].csr, PWM_CH0_CSR_EN_BITS);   // = pwm_set_enabled(false), without flash
    // Wrapped but not counted yet (PWM interrupt was blocked)?
    if (pwm_hw->intr & (1u << slice)) {
      pwm_clear_irq(slice);
      if (pos != target) pos = pos + direction;
    }
    running = false;
    stopReason = s;
    lastStop = s;
  }
  restore_interrupts(irq);
}

static void __not_in_flash_func(pwmIsr)() {
  if (!(pwm_hw->ints & (1u << slice))) return;          // shared interrupt: not ours
  pwm_clear_irq(slice);
  if (!running) return;
  pos = pos + direction;                                  // a new pulse has begun
  if (pos == target) halt(StopReason::TARGET);                // waits until this last pulse is finished
}

// Start a move by 'steps' (+ = down) with the top speed vMaxMmS.
// 0 steps: immediately "target reached" (without movement).
static bool startMove(int32_t steps, float vMaxMmS) {
  if (running || !initOk) return false;
  if (steps == 0) { stopReason = StopReason::TARGET; return true; }
  if (P.stepsPerMm <= 0.0f) return false;
  if (P.enaMode != 0 && !enaOn) return false;
  if (steps > 0 && sensorKind != SensorGuard::OK) {   // load unknown: upward moves only
    stopReason = StopReason::SENSOR;
    lastStop = StopReason::SENSOR;
    return false;
  }
  if (samplesStale()) {
    stopReason = StopReason::NO_SAMPLES;
    lastStop = StopReason::NO_SAMPLES;
    return false;
  }

  direction = (steps > 0) ? 1 : -1;
  setOutput(pDir, (direction > 0) ? P.dirDown : !P.dirDown);
  busy_wait_us_32(DIR_SETUP_US);

  vMax = vMaxMmS * P.stepsPerMm;
  if (vMax < F_MIN_HZ) vMax = F_MIN_HZ;
  if (vMax > F_MAX_HZ) vMax = F_MAX_HZ;
  acc = P.accMmS2 * P.stepsPerMm;
  if (acc < 10.0f) acc = 10.0f;
  vStart = sqrtf(acc);                                   // approx. the speed after half a step
  if (vStart < F_MIN_HZ) vStart = F_MIN_HZ;
  if (vStart > vMax) vStart = vMax;
  vNow = vStart;
  setFrequency(vNow);

  const uint32_t irq = save_and_disable_interrupts();
  target = pos + steps;
  stopReason = StopReason::NONE;
  pwm_set_counter(slice, 0);
  pwm_clear_irq(slice);
  running = true;
  gpio_set_outover(pPulse, GPIO_OVERRIDE_NORMAL);
  pwm_set_enabled(slice, true);                          // pulse 1 begins immediately
  pos = pos + direction;
  if (pos == target) halt(StopReason::TARGET);
  restore_interrupts(irq);
  lastRampUs = time_us_32();
  return true;
}

// Trapezoidal ramp: accelerate to vMax, brake in time before the target
static void updateRamp() {
  const uint32_t now = time_us_32();
  const uint32_t dtUs = now - lastRampUs;
  if (dtUs < RAMP_US) return;
  lastRampUs = now;
  const float dt = dtUs * 1.0e-6f;
  const int32_t remaining = (target - pos) * direction;          // remaining steps
  const float brakingDistance = vNow * vNow / (2.0f * acc);
  if ((float)remaining <= brakingDistance) vNow -= acc * dt;
  else if (vNow < vMax)        vNow += acc * dt;
  if (vNow < vStart) vNow = vStart;
  if (vNow > vMax)   vNow = vMax;
  const uint32_t irq = save_and_disable_interrupts();
  if (running) setFrequency(vNow);
  restore_interrupts(irq);
}

// Return after calibration: to the return position above the contact (0 = to the start position).
// The return position may be above the start position, but at most the usable stroke (strokeMm) above the contact.
static void returnStroke() {
  state = State::RETURN;
  int32_t target = startPos;
  if (P.calReturnSteps > 0) {
    int32_t r = P.calReturnSteps;
    const int32_t stroke = (int32_t)lroundf(P.strokeMm * P.stepsPerMm);
    if (r > stroke) r = stroke;
    target = contactPos - r;
  }
  if (!startMove(target - pos, P.vJogMmS)) {
    state = State::READY;
    report(EventType::CAL_ERROR, stopReason == StopReason::NONE ? StopReason::COMMAND : stopReason);
  }
}

// ----- Press process: sub-steps -----
static void pressAbort(StopReason g) {
  recordPhase = 0;
  state = State::READY;
  report(EventType::PRESS_ERROR, g == StopReason::NONE ? StopReason::COMMAND : g, pos, 0);
}

static void pressReturn() {
  recordPhase = 0;
  state = State::PR_RETURN;
  if (!startMove(startPos - pos, P.vReturnMmS)) pressAbort(stopReason);
}

static void pressDown() {
  state = State::PR_PRESSING;
  recordPhase = PHASE_PRESSING;
  int32_t end = P.pressEnd;
  if (P.compQ20 > 0 && P.pressEndMax > P.pressEnd) {
    // Compensation: the move reaches to the largest compensation, sampleIsr() halts at the compensated target
    dieStop.start(pos);
    __dmb();
    compActive = true;
    end = P.pressEndMax;
  }
  if (!startMove(end - pos, P.vPressMmS)) { compActive = false; pressAbort(stopReason); }
}

// Reaction to the end of a partial move
static void runSequence() {
  if (running || state == State::READY) return;
  const StopReason g = stopReason;
  switch (state) {
    case State::MOVING:
      state = State::READY;
      report(EventType::MOVE_DONE, g, pos);
      break;

    case State::SEARCH:
      contactArmed = false;
      if (g == StopReason::CONTACT) {
        contactPos = pos;
        // Overtravel: to contact + N steps, the maximum force stops earlier
        state = State::OVERTRAVEL;
        if (!startMove(P.overSteps, P.vSearchMmS)) {
          state = State::READY;
          report(EventType::CAL_ERROR, stopReason);
        }
      } else {
        state = State::READY;
        report(EventType::CAL_ERROR, g == StopReason::TARGET ? StopReason::NO_CONTACT : g);
      }
      break;

    case State::OVERTRAVEL:
      if (g == StopReason::TARGET || g == StopReason::FORCE) {
        endPos = pos;
        endLoad = loadMean;
        overReason = g;
        returnStroke();
      } else {
        state = State::READY;
        report(EventType::CAL_ERROR, g);
      }
      break;

    case State::RETURN:
      state = State::READY;
      if (g == StopReason::TARGET) {
        // Put the zero point on the tool endpoint (first contact)
        const uint32_t irq = save_and_disable_interrupts();
        pos = pos - contactPos;
        simTool -= contactPos;                       // simulation: move the world along
        simTop -= contactPos;
        restore_interrupts(irq);
        referenced = true;
        report(EventType::CAL_DONE, overReason, contactPos - startPos, endPos - contactPos, endLoad);
      } else {
        report(EventType::CAL_ERROR, g);
      }
      break;

    // ----- Press process -----
    case State::PR_APPROACH:
      if (g == StopReason::TARGET) {
        pressDown();
      } else if (g == StopReason::FORCE) {
        pressErrorAfterReturn = true;                    // workpiece higher than the approach point
        pressReason = g;
        pressReturn();
      } else {
        pressAbort(g);
      }
      break;

    case State::PR_PRESSING:
      pressStop = compActive && (g == StopReason::DIE_STOP || (g == StopReason::FORCE && dieStop.pushing));
      compActive = false;
      if (g == StopReason::TARGET || g == StopReason::FORCE || g == StopReason::DIE_STOP) {
        pressReason = g;
        pressEndPos = pos;
        if (P.holdMs > 0) {
          state = State::PR_HOLDING;
          recordPhase = PHASE_HOLDING;
          stopReason = StopReason::NONE;                      // from here on: detect stop command/button
          holdStartMs = millis();
        } else {
          pressReturn();
        }
      } else {
        pressAbort(g);
      }
      break;

    case State::PR_HOLDING:
      if (g != StopReason::NONE) pressAbort(g);
      else if (millis() - holdStartMs >= P.holdMs) pressReturn();
      break;

    case State::PR_RETURN:
      state = State::READY;
      if (g != StopReason::TARGET) {
        report(EventType::PRESS_ERROR, g, pos, 0);
      } else if (pressErrorAfterReturn) {
        report(EventType::PRESS_ERROR, pressReason, pos, 1);
      } else {
        report(EventType::PRESS_DONE, pressReason, pressEndPos, pressStop ? 1 : 0);
      }
      break;

    default:
      state = State::READY;
      break;
  }
}

static void execute(CommandType t, int32_t steps, const Param &p) {
  const bool idle = !running && state == State::READY;
  if (idle) applyParameters(p);
  switch (t) {
    case CommandType::PARAM:
      break;

    case CommandType::ENA_ON:
    case CommandType::ENA_OFF:
      if (!idle) break;
      enaOn = (t == CommandType::ENA_ON);
      applyEna();
      break;

    case CommandType::ZERO:
      if (!idle) break;
      {
        const uint32_t irq = save_and_disable_interrupts();
        simTool -= pos;                              // simulation: move the world along
        simTop -= pos;
        pos = 0;
        restore_interrupts(irq);
      }
      referenced = true;
      break;

    case CommandType::MOVE:
      if (!idle) break;
      if (alarmActive) { report(EventType::MOVE_DONE, StopReason::ALARM, pos); break; }
      state = State::MOVING;
      if (!startMove(steps, P.vJogMmS)) {
        state = State::READY;
        report(EventType::MOVE_DONE, stopReason == StopReason::NONE ? StopReason::COMMAND : stopReason, pos);
      }
      break;

    case CommandType::CALIBRATE: {
      if (!idle) break;
      if (alarmActive) { report(EventType::CAL_ERROR, StopReason::ALARM); break; }
      referenced = false;
      simPart = false;                             // simulation: calibrate without a workpiece
      startPos = pos;
      contactReference = loadFilter.slow();                     // load before the move starts (tool in the air)
      contactArmed = true;
      state = State::SEARCH;
      const int32_t travel = (int32_t)lroundf(P.strokeMm * P.stepsPerMm);
      if (!startMove(travel, P.vSearchMmS)) {
        contactArmed = false;
        state = State::READY;
        report(EventType::CAL_ERROR, stopReason == StopReason::NONE ? StopReason::COMMAND : stopReason);
      }
      break;
    }

    case CommandType::PRESS: {
      if (!idle) break;
      if (alarmActive) { report(EventType::PRESS_ERROR, StopReason::ALARM, pos, 0); break; }
      if (!referenced || P.pressEnd <= pos) { report(EventType::PRESS_ERROR, StopReason::COMMAND, pos, 0); break; }
      startPos = pos;
      pressReason = StopReason::NONE;
      pressErrorAfterReturn = false;
      if (P.simulation) simInsertPart();         // simulation: new workpiece for every press
      if (pos < P.pressApproach && P.pressApproach < P.pressEnd) {
        state = State::PR_APPROACH;                   // approach to the approach point
        if (!startMove(P.pressApproach - pos, P.vApproachMmS)) pressAbort(stopReason);
      } else {
        pressDown();                                // already below the approach point
      }
      break;
    }

    default:
      break;
  }
}

static void buttonsAndAlarm() {
  // STOP button (to GND, pull-up): immediately, without debouncing
  if (!gpio_get(pStop)) {
    if (running) halt(StopReason::BUTTON);
    contactArmed = false;
    if (!running && state != State::READY && stopReason == StopReason::NONE) stopReason = StopReason::BUTTON;
  }

  // START button (to GND, pull-up): debounced, only reports; core 0 checks and starts
  const bool start = !gpio_get(pStart);
  const uint32_t ms = millis();
  if (start != startOld) { startOld = start; startChangeMs = ms; }
  if (ms - startChangeMs >= DEBOUNCE_MS && start != startDebounced) {
    startDebounced = start;
    if (start) report(EventType::START_BUTTON, StopReason::NONE);
  }

  // Alarm output of the driver (e.g. following error, overcurrent)
  bool alarm = false;
  if (P.almMode == 1) alarm = !gpio_get(pAlm);
  else if (P.almMode == 2) alarm = gpio_get(pAlm);
  if (alarm && running) halt(StopReason::ALARM);
  if (alarm && !alarmActive) report(EventType::ALARM, StopReason::ALARM, pos);
  alarmActive = alarm;
}

// ---------------------------------------------------------------------------
// Public functions (core 1)
// ---------------------------------------------------------------------------
void init(uint8_t pinPulse, uint8_t pinDir, uint8_t pinEna, uint8_t pinAlm,
          uint8_t pinStart, uint8_t pinStop) {
  pPulse = pinPulse; pDir = pinDir; pEna = pinEna; pAlm = pinAlm; pStart = pinStart; pStop = pinStop;

  gpio_init(pDir);   gpio_set_dir(pDir, GPIO_OUT);
  gpio_init(pEna);   gpio_set_dir(pEna, GPIO_IN);
  gpio_init(pAlm);   gpio_set_dir(pAlm, GPIO_IN);   gpio_pull_up(pAlm);
  gpio_init(pStart); gpio_set_dir(pStart, GPIO_IN); gpio_pull_up(pStart);
  gpio_init(pStop); gpio_set_dir(pStop, GPIO_IN); gpio_pull_up(pStop);

  // The MOSFET level shifter passes the current of the HB808C's optocoupler LED (approx. 7-16 mA)
  // into the Pico pin -> 12 mA instead of the default 4 mA. The setting is in the pad register
  // and is kept when ENA switches between input and output.
  gpio_set_drive_strength(pPulse, GPIO_DRIVE_STRENGTH_12MA);
  gpio_set_drive_strength(pDir,  GPIO_DRIVE_STRENGTH_12MA);
  gpio_set_drive_strength(pEna,  GPIO_DRIVE_STRENGTH_12MA);

  // First force PUL to its idle level and only then hand it to the PWM: otherwise the PWM output
  // could briefly show a pulse during setup (compare value set, slice off).
  // Only startMove() switches the pin back to the PWM output.
  pulseIdleLevel();
  gpio_set_function(pPulse, GPIO_FUNC_PWM);
  slice = pwm_gpio_to_slice_num(pPulse);
  channel = pwm_gpio_to_channel(pPulse);
  pwm_config c = pwm_get_default_config();
  pwm_config_set_clkdiv(&c, (float)clock_get_hz(clk_sys) / 1.0e6f);
  pwm_config_set_wrap(&c, 999);
  pwm_init(slice, &c, false);
  pwm_set_chan_level(slice, channel, PULSE_TICKS);
  initOk = true;
  applyParameters(P);

  pwm_clear_irq(slice);
  pwm_set_irq_enabled(slice, true);
  irq_add_shared_handler(PWM_IRQ_WRAP, pwmIsr, PICO_SHARED_IRQ_HANDLER_DEFAULT_ORDER_PRIORITY);
  irq_set_enabled(PWM_IRQ_WRAP, true);                   // on core 1 (the calling core)
}

void step() {
  if (!initOk) return;

  if (stopRequest) {
    stopRequest = false;
    contactArmed = false;
    if (running) halt(StopReason::COMMAND);
    else if (state != State::READY) stopReason = StopReason::COMMAND;
  }

  const CommandType t = cmdType;
  if (t != CommandType::NONE) {
    __dmb();
    const Param p = cmdParam;
    const int32_t s = cmdSteps;
    __dmb();
    cmdType = CommandType::NONE;
    execute(t, s, p);
  }

  buttonsAndAlarm();

  // Report a sensor fault to core 0: the start immediately, the end only after 500 ms without a fault
  // (no flutter at the clipping limit). report() only here, never from interrupts.
  {
    const uint8_t sa = sensorKind;
    const uint32_t ms = millis();
    if (sa != SensorGuard::OK) {
      sensorOkMs = ms;
      if (sensorReported != sa) { sensorReported = sa; report(EventType::SENSOR, StopReason::SENSOR, sa, sensorRaw); }
    } else if (sensorReported != SensorGuard::OK && ms - sensorOkMs >= 500) {
      sensorReported = SensorGuard::OK;
      report(EventType::SENSOR, StopReason::NONE, SensorGuard::OK, sensorRaw);
    }
  }

  if (running) {
    if (samplesStale()) halt(StopReason::NO_SAMPLES);
    else updateRamp();
  }
  runSequence();
}

// Pressing with compliance compensation (from sampleIsr, downward move): halt at the compensated target or when
// the force before it rises about as steeply as on the frame (die stop). m = load (mean over 4).
static inline __attribute__((always_inline)) void checkCompensation(int32_t m) {
  const int32_t p = pos;
  const int32_t comp = (int32_t)(((int64_t)(m - P.compRef) * P.compQ20) >> 20);
  const int32_t remaining = P.pressEnd + comp - p;              // steps to the compensated target
  if (!dieStop.pushing && remaining + P.pressBeyond <= 0) { halt(StopReason::TARGET); return; }   // seat until the die stop: with reserve
  if (dieStop.seat(p, m, remaining, P.blockLong, P.pushCounts)) halt(StopReason::DIE_STOP);
}

void __not_in_flash_func(sampleIsr)(uint32_t tMicros, int32_t counts) {
  lastSampleUs = tMicros;
  samplesSeen = true;
  // Sensor plausible? In the simulation the load comes from the model, so the raw value does not count.
  const uint8_t kind = sensor.check(counts);
  const uint8_t sf  = P.simulation ? (uint8_t)SensorGuard::OK : kind;
  sensorKind = sf;
  sensorRaw = counts;
  const int32_t load = P.simulation ? simLoad()                   // simulation: load from the position
                                    : (counts - P.tare) * P.sign;   // > 0 = load
  const int32_t m = loadFilter.add(load);
  loadMean = m;

  const uint8_t phase = recordPhase;
  if (phase != 0) {
    const uint32_t k = sampleHead;
    if (k - sampleTail < SAMPLES_N) {
      PressSample &pr = samples[k & (SAMPLES_N - 1)];
      pr.tMicros = tMicros; pr.position = pos; pr.load = load; pr.phase = phase;
      __dmb();
      sampleHead = k + 1;
    } else {
      samplesLost = samplesLost + 1;
    }
  }

  if (running && direction > 0) {                                   // limit downward moves only
    if (sf != SensorGuard::OK) {
      halt(StopReason::SENSOR);                                    // load unknown: halt immediately
    } else if (load >= P.maxCounts) {
      halt(StopReason::FORCE);
    } else if (contactArmed && m - contactReference >= P.contactCounts) {
      contactArmed = false;
      halt(StopReason::CONTACT);
    } else if (compActive) {
      checkCompensation(m);
    }
  }
}

// ---------------------------------------------------------------------------
// Public functions (core 0)
// ---------------------------------------------------------------------------
bool send(CommandType type, int32_t steps, const Param &p) {
  if (cmdType != CommandType::NONE) return false;
  cmdParam = p;
  cmdSteps = steps;
  __dmb();
  cmdType = type;
  return true;
}

void stop() { stopRequest = true; }

// Emergency (core 1 hangs): only register accesses through the atomic aliases, no waiting for core 1.
// Position and state are wrong afterwards - only use before a restart.
void emergencyStop() {
  if (!initOk) return;
  pulseIdleLevel();                 // pin to idle level immediately, even in the middle of a pulse
  pwm_set_enabled(slice, false);
}

Status status() {
  Status s;
  s.state      = state;
  s.running       = running;
  s.referenced = referenced;
  s.alarm        = alarmActive;
  s.enaOn       = enaOn;
  s.position     = pos;
  s.loadCounts   = loadMean;
  s.lastStop = lastStop;
  s.sensor       = sensorKind;
  return s;
}

bool getEvent(Event &e) {
  const uint32_t end = eventTail;
  if (eventHead == end) return false;
  __dmb();
  e = events[end % EVENT_N];
  __dmb();
  eventTail = end + 1;
  return true;
}

bool getRecorded(PressSample &p) {
  const uint32_t end = sampleTail;
  if (sampleHead == end) return false;
  __dmb();
  p = samples[end & (SAMPLES_N - 1)];
  __dmb();
  sampleTail = end + 1;
  return true;
}

uint32_t recordingLost() { return samplesLost; }

bool busy() {
  return running || state != State::READY || cmdType != CommandType::NONE;
}

const char *stateText(State z) {
  switch (z) {
    case State::READY:    return "ready";
    case State::MOVING:     return "moving";
    case State::SEARCH:     return "contact search";
    case State::OVERTRAVEL: return "overtravel";
    case State::RETURN:   return "return";
    case State::PR_APPROACH:  return "press: approach";
    case State::PR_PRESSING: return "press: pressing";
    case State::PR_HOLDING:   return "press: holding";
    case State::PR_RETURN:  return "press: return";
  }
  return "?";
}

const char *stopText(StopReason s) {
  switch (s) {
    case StopReason::NONE:         return "-";
    case StopReason::TARGET:         return "target reached";
    case StopReason::CONTACT:      return "contact detected";
    case StopReason::FORCE:        return "maximum force reached";
    case StopReason::ALARM:        return "alarm from the driver";
    case StopReason::BUTTON:       return "STOP button";
    case StopReason::COMMAND:       return "stop command";
    case StopReason::NO_SAMPLES:    return "no samples";
    case StopReason::NO_CONTACT: return "no contact found within the stroke";
    case StopReason::SENSOR:       return "sensor fault (reading clipped/frozen)";
    case StopReason::DIE_STOP:     return "die stop";
  }
  return "?";
}

}  // namespace drive
