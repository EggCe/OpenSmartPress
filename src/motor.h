/*
 * motor.h - Drive on core 0: parameters, safety checks, messages, commands
 *
 * The movement itself and the force monitoring run on core 1 (drivers/Drive.cpp).
 * Force limits are converted here to counts with the current tare and factor and
 * sent to core 1 with every command.
 */
#pragma once

#include <Arduino.h>
#include "drivers/Drive.h"

bool driveSend(drive::CommandType t, int32_t steps);   // with the current parameters
void driveEvents();                                     // from loop(): messages from core 1
void motorCommand(const char *a1, const char *a2);             // command 'mot'
void motorParameter(const char *name, const char *value);      // command 'mp'
double motorMaxForceG();                                      // effective maximum force (<= rated load)
bool motorEndpointCurrent();                                  // stroke calibrated since power-on
float motorCompliance();                                  // compliance compensation in µm/N (0 = off)
bool motorDieStopMode();                                  // seat until the die stop is detected ('mp diestop 1')
int32_t motorPressEndMax();                                 // furthest travel when seating (steps, with compensation)
bool motorSimulation();                                       // simulation without a motor active
void motorSetSimulation(bool an);                          // command 'sim on|aus'
void motorSimParameter(const char *name, const char *value);    // command 'sim <name> <value>' or 'sim par'

// Parameters of the force model (RAM only; the press page remembers them in the browser)
struct SimSettings {
  float toolMm;         // virtual tool this far below the position at switch-on
  float pathMm;              // height of the workpiece above the tool = insertion path
  float fminG, fmaxG;       // peak force per press, random between these
  float noiseG;          // noise +- g
  float crackPercent;        // share of presses with a crack
  float peakPercent;      // insertion peak in % of the peak force
};
const SimSettings &motorSimSettings();
