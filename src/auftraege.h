/*
 * auftraege.h - Non-blocking jobs over n samples (core 0):
 *               tare, calibration, noise analysis and noise comparison of several data rates
 */
#pragma once

#include <Arduino.h>
#include "statistik.h"

enum Job : uint8_t {
  JOB_NONE = 0, JOB_TARE, JOB_CALIBRATE, JOB_NOISE, JOB_COMPARE
};

constexpr uint8_t COMPARE_MAX = 16;
extern const float COMPARE_DEFAULT[8];

bool jobRunning();                                  // job or noise comparison active
void startJob(Job a, uint32_t n, uint32_t discard = 0);
void startCalibration(float weightG, uint32_t n);
void abortJob(const char *reason);
void jobClipped();                            // the ADC was clipped during recording
// Pass a sample to a running job. Returns true if a job was running.
bool jobSample(const ADS1256::Sample &m);

void startCompare(float seconds, const float *rates, uint8_t count);
bool compareDue();                               // next rate change is pending
void compareStep();                               // from loop(), not during processing

// Last noise analysis ('n') and last complete noise comparison ('nv') for the MCP diagnosis
bool    lastNoiseAnalysis(NoiseResult &e, uint32_t &timeMs);          // false: none since power-on
uint8_t lastNoiseCompare(const NoiseResult *&e, uint32_t &timeMs); // number of rates, 0 = none
