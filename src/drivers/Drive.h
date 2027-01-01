/*
 * Drive.h - Control of the closed-loop stepper driver HB808C (PUL/DIR/ENA)
 *             with force-monitored endpoint calibration and press process
 *
 * Runs entirely on core 1 (the same core as the ADS1256 interrupt):
 *   - Step generation in hardware with one PWM channel of the RP2350. Every step
 *     triggers a short interrupt that counts the position and stops exactly at the target.
 *   - sampleIsr() is called from the ADS1256 interrupt for EVERY sample and stops
 *     a downward move immediately on contact or maximum force.
 *   - step() is called from loop1(): ramps, sequence of calibration and press
 *     process, buttons, alarm input, monitoring of the samples.
 *
 * Press process (CommandType::PRESS): rapid to pressApproach, at vPressMmS to pressEnd
 * (calibrated endpoint; maximum force ends it earlier), hold time, back to the start
 * position. With compliance compensation (compQ20 > 0) the end is lower by the frame
 * deflection at the current force; a die stop before it ends the press earlier
 * (DieStopGuard). While pressing and holding, sampleIsr() writes every sample
 * (position + load) into a ring buffer that core 0 empties with getRecorded().
 *
 * Simulation (Param::simulation): without a motor the step pulses go nowhere, the position
 * still counts. sampleIsr() replaces the measured load by a model: a virtual tool (stiff)
 * and, for every press, a virtual workpiece with a random peak force. The ADC still clocks
 * the samples.
 *
 * A sensor fault (SensorGuard: raw value clipped or frozen) stops every downward move
 * immediately (StopReason::SENSOR) and prevents its start; upward moves (unloading) stay possible.
 *
 * Interrupt routines and everything they call live in RAM (__not_in_flash_func): the
 * flash cache is shared with core 0 (WLAN), cache misses would make the reaction time vary.
 *
 * Core 0 only uses: send(), stop(), status(), getEvent(), getRecorded().
 *
 * Positions are in steps, positive = down. After a calibration position 0 is the
 * tool endpoint (first contact).
 */
#pragma once

#include <Arduino.h>
#include "DieStopGuard.h"

namespace drive {

// Parameters that core 0 sends along with every command (force values already in counts)
struct Param {
  float    stepsPerMm = 0.0f;   // 0 = not configured -> no movement
  uint8_t  dirDown         = 1;      // DIR level (logical) for "down"
  uint8_t  inverted    = 0;      // 1: PUL/DIR/ENA inverted (common anode + transistor)
  uint8_t  enaMode      = 0;      // 0: ENA not connected, 1: optocoupler on = motor off, 2: optocoupler on = motor on
  uint8_t  almMode      = 0;      // 0: alarm input off, 1: alarm at LOW, 2: alarm at HIGH
  float    vSearchMmS      = 1.0f;   // contact search and overtravel
  float    vJogMmS     = 5.0f;   // jogging and return
  float    accMmS2       = 20.0f;  // acceleration
  float    strokeMm         = 45.0f;  // maximum search travel
  int32_t  overSteps = 10;     // overtravel after the contact
  int32_t  calReturnSteps = 0;   // return position after calibration above the contact (0 = start position)
  // Force (calculated by core 0 from tare and factor)
  int32_t  tare          = 0;      // counts without load
  int32_t  sign    = 1;      // +1/-1 so that load is positive (sign of the factor)
  int32_t  contactCounts = 1000;   // contact: load change relative to the start
  int32_t  maxCounts     = 500000; // maximum force above tare: a downward move stops immediately
  // Press process (absolute positions, 0 = tool endpoint)
  int32_t  pressApproach = 0;      // end of the rapid move, from here at vPressMmS
  int32_t  pressEnd    = 0;      // end of pressing (calibrated actual endpoint)
  float    vPressMmS     = 1.0f;   // press speed
  float    vApproachMmS   = 3.0f;   // approach to pressApproach
  float    vReturnMmS     = 3.0f;   // return after pressing
  uint32_t holdMs        = 0;      // hold time at the end
  // Compliance compensation while pressing: the frame springs back under the seating force, so the
  // motor position alone does not hit the endpoint of the die. The target is the point where
  // pos - (load - compRef) * compliance = pressEnd (the same true position as during calibration).
  // A steep force rise before it (die stop) ends pressing as well.
  int32_t  compQ20  = 0;      // compliance in steps per count x 2^20 (0 = off)
  int32_t  compRef  = 0;      // load at the calibrated endpoint (counts above tare)
  int32_t  pressEndMax = 0;      // furthest travel while pressing (pressEnd + largest compensation)
  int32_t  pressBeyond = 0;      // > 0: seat until the die stop - halt at the target only this many steps beyond it
  int32_t  pushCounts = 0;       // press-on force after the detected die stop (counts, 0 = halt at the detection)
  DieStopGuard::Limit blockLong;   // die stop detection while pressing
  // Simulation without motor and load: the force is calculated from the position in the ADC interrupt
  uint8_t  simulation     = 0;
  float    countsPerGram = 16.1f; // |factor|, converts the simulated force to counts
  float    simToolMm  = 15.0f; // virtual tool this far below the position at switch-on
  float    simHeightMm     = 3.0f;  // the virtual workpiece stands this far above the tool
  float    simFminG       = 25000.0f;   // peak force per press, random between min and max
  float    simFmaxG       = 35000.0f;
  float    simNoiseG   = 30.0f;      // noise approx. +- this many grams
  float    simCrackFraction  = 1.0f / 12.0f;   // share of presses with a crack (0..1)
  float    simPeak      = 0.12f;      // insertion peak as a fraction of the peak force (0 = none)
};

enum class State : uint8_t {
  READY = 0, MOVING, SEARCH, OVERTRAVEL, RETURN,
  PR_APPROACH, PR_PRESSING, PR_HOLDING, PR_RETURN
};

enum class StopReason : uint8_t {
  NONE = 0, TARGET, CONTACT, FORCE, ALARM, BUTTON, COMMAND, NO_SAMPLES, NO_CONTACT,
  SENSOR,           // raw value clipped or frozen (SensorGuard): load unknown
  DIE_STOP          // pressing: die stop detected (force rises as steeply as on the frame)
};

enum class CommandType : uint8_t { NONE = 0, MOVE, CALIBRATE, ZERO, ENA_ON, ENA_OFF, PARAM, PRESS };

enum class EventType : uint8_t {
  NONE = 0, MOVE_DONE, CAL_DONE, CAL_ERROR, START_BUTTON, ALARM, PRESS_DONE, PRESS_ERROR,
  SENSOR            // sensor fault begins (a = SensorGuard::Kind) or ends (a = 0)
};

struct Event {
  EventType type   = EventType::NONE;
  StopReason       reason = StopReason::NONE;
  int32_t     a = 0, b = 0, c = 0;
  // CAL_DONE:    a = contact depth from the start, b = overtravel, c = force (counts above tare)
  // PRESS_DONE:  reason = TARGET, FORCE or DIE_STOP (end of pressing), a = position at the end of pressing,
  //              b = 1: die stop detected (also if the maximum force came before the press-on force)
  // PRESS_ERROR: reason = cause of the abort, a = position, b = 1: returned to the start position
  // SENSOR:      a = SensorGuard::Kind (0 = fine again), b = last raw value
};

// One sample of the press process (from the ADC interrupt). 12 instead of 16 bytes: the phase
// sits in the upper 2 bits of the position (+-536 million steps are enough for any stroke).
enum : uint8_t { PHASE_PRESSING = 2, PHASE_HOLDING = 3 };
struct PressSample {
  uint32_t tMicros;
  int32_t  position : 30; // steps
  uint32_t phase    : 2;  // PHASE_PRESSING / PHASE_HOLDING
  int32_t  load;          // counts above tare, load positive
};
static_assert(sizeof(PressSample) == 12, "PressSample must be 12 bytes");

struct Status {
  State state;
  bool    running;
  bool    referenced;   // position refers to the tool endpoint
  bool    alarm;
  bool    enaOn;
  int32_t position;       // steps, + = down
  int32_t loadCounts;     // current load above tare (counts, mean over 4 values)
  StopReason   lastStop;
  uint8_t sensor;         // SensorGuard::Kind (0 = fine; always 0 in the simulation)
};

// ----- Core 1 -----
void init(uint8_t pinPulse, uint8_t pinDir, uint8_t pinEna, uint8_t pinAlm,
          uint8_t pinStart, uint8_t pinStop);
void step();                                    // from loop1()
void sampleIsr(uint32_t tMicros, int32_t counts); // from the ADS1256 interrupt

// ----- Core 0 -----
bool    send(CommandType type, int32_t steps, const Param &p);   // false = core 1 still busy
void    stop();                                   // stop immediately (priority over everything)
void    emergencyStop();                                 // block pulses in hardware, even if core 1 hangs (before a restart)
Status  status();
bool    getEvent(Event &e);
bool    busy();                            // moving, calibration or press process running
bool    getRecorded(PressSample &p);               // next sample of the press process
uint32_t recordingLost();                   // samples discarded because the ring buffer was full
const char *stateText(State z);
const char *stopText(StopReason s);

}  // namespace drive
