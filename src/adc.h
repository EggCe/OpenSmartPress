/*
 * adc.h - ADS1256 and mailbox between the cores
 *
 * Core 1 does all SPI accesses (init, data rate, self-calibration, registers)
 * and serves the DRDY interrupt. Core 0 posts jobs through a single-slot
 * mailbox and waits for completion. Samples travel from core 1 to core 0
 * through the driver's ring buffer (ads.popSample).
 */
#pragma once

#include <Arduino.h>
#include "treiber/ADS1256.h"

extern ADS1256 ads;
extern bool    adsOk;          // ADS1256 initialised and in continuous mode

// ----- Core 0 -----
// Set the SPI pins, register the DRDY callback (runs in the interrupt on core 1) and initADS().
void adcStart(ADS1256::DrdyCallback cb);
bool initADS();                                    // (re)initialise and report the result
bool setRate(uint8_t code, bool announce);         // set the data rate, reset filter and web data
bool adcSelfCalibration();                      // false: timeout or continuous mode not restarted
// Read the registers. Returns false: core 1 did not answer.
// continuousOk = false: RDATAC did not start again afterwards.
bool adcReadRegisters(uint8_t regs[ADS1256::REG_COUNT], bool &continuousOk);
uint32_t blockLength10();                          // raw values per 0.1 s (0 below 20 SPS)
uint32_t defaultN(float seconds, uint32_t minimum);   // number of samples for a duration

// ----- Core 1 -----
void adcCore1Step();                            // from loop1(): handle a pending job
