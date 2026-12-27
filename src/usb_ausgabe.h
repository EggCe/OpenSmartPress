/*
 * usb_ausgabe.h - Sample output over USB
 *
 *   Mode 1 readable, 3 plotter: weight from the filter (throttled)
 *   Mode 2 CSV:    "seq,t_us,roh" per sample
 *   Mode 4 binary: 8-byte frames  A5 5A | seq u16 LE | counts i24 LE | CRC-8 over bytes 2..6
 *
 * Change the format of CSV, binary frame and #CFG only together with the README (data formats).
 */
#pragma once

#include <Arduino.h>
#include "treiber/ADS1256.h"

enum OutputMode : uint8_t {
  MODE_OFF = 0, MODE_READABLE = 1, MODE_CSV = 2, MODE_PLOTTER = 3, MODE_BINARY = 4
};

void outputSample(const ADS1256::Sample &m);   // per sample, depending on cfg.mode
void setMode(uint8_t m);
void sendCfg();                            // "#CFG ..." with all conversion values
void flushOutput();                        // send buffered CSV/binary data now
