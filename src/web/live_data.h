/*
 * live_data.h - Data for the web UI (core 0, for every sample)
 *
 * Graph points (mean/min/max/smoothed, 50 per second) in a ring buffer
 * and the live statistics over webStatSec seconds at the full data rate.
 */
#pragma once

#include <Arduino.h>
#include "../statistics.h"

// One point for the web graph (summary of graphLength raw values)
struct GraphPoint {
  uint32_t tMs;         // timestamp of the last value (ms since start)
  float    mean;      // Counts
  int32_t  minimum;
  int32_t  maximum;
  float    smoothed;  // counts, output of the smoothing filter
};

constexpr uint32_t POINTS_SIZE = 1024;      // power of two, approx. 20 s of history

// Read access for /daten
extern GraphPoint          points[POINTS_SIZE];
extern uint32_t       pointCounter;            // total points created
extern uint32_t       graphLength;             // raw values per point
extern NoiseResult webResult;                  // last completed live statistics
extern uint32_t       webResultId;                // 0 = no result yet
extern double         webResultSmooth;             // sigma smoothed in counts (0 = too few values)
extern float          webStatSec;              // duration of the live statistics

void graphReset();                             // after a rate change
void webStatReset();                           // after a rate change or a new duration
void liveTimeRestart();                       // restart the time axis (after 'init')
void webClipped();                        // ADC clipped: note it in the current window
void webRecord(const ADS1256::Sample &m);
