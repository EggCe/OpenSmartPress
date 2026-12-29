/*
 * filter.h - Smoothing: moving average over cfg.filterMs, independent of the data rate
 *
 * Every filterBlockLength() raw values are combined into a block sum; the average
 * runs over the last filterBlocks() blocks (max. 256). For short times one block =
 * one sample, which makes it an exact moving average.
 */
#pragma once

#include <Arduino.h>

// Must be called after every change of the data rate or cfg.filterMs.
void     filterReset();
void     filterUpdate(int32_t x);
double   filterMean();           // smoothed value in counts
double   filterSeconds();         // actual window length after rounding
uint16_t filterBlocks();          // number of blocks in the window
uint32_t filterBlockLength();      // raw values per block

double   toGrams(double counts);   // (counts - tare) / factor
