/*
 * encoder.h - Test command 'enc': count along with the encoder of the closed-loop motor
 *
 * For troubleshooting only: EA+/EB+ of the motor encoder through voltage dividers (5 V -> 3.3 V)
 * to PIN_ENCODER_A/B, GND to EGND. Core 1 polls the pins in loop1() and evaluates the
 * quadrature (4 counts per line), core 0 reports the position.
 * One revolution by hand gives 4 x the line count (e.g. 4000 for 1000 lines).
 */
#pragma once

#include <Arduino.h>

void encoderCommand(const char *a1);   // command 'enc' (core 0): enc | enc 0 | enc aus
void encoderStep();                // from loop(): report the count when it changes
void encoderCore1Step();           // from loop1(): poll the pins and count
