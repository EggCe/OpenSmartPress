/*
 * processing.h - Fetch and process samples on core 0
 *
 * For every sample: smoothing, monitoring (overload, ADC clipping), web graph and
 * statistics, zero-point history, running job, USB output. Also the detection of a
 * DRDY timeout.
 */
#pragma once

#include <Arduino.h>
#include "zero_point.h"

// From loop(): process pending samples (max. 1024 per call), otherwise check the timeout.
void fetchSamples();

// Call after pauses without samples (ADC job, writing flash, rate change) so that no
// false DRDY timeout is reported. resetReport: clear the timeout state.
void sampleTimeoutRestart(bool resetReport = false);

// Zero point at rest (drive idle, no job), one entry every 2 min (zero_point.h), for the MCP diagnosis
const ZeroHistory &zeroHistory();
