/*
 * presse.h - Press process on core 0: start checks, recording of force over path,
 *            statistics, saving in the active batch
 *
 * The movement runs on core 1 (drive, CommandType::PRESS). Core 0 empties the sample
 * buffer in pressStep(), combines the samples into at most PRESS_POINTS_MAX path
 * sections and calculates the statistics exactly from all samples.
 * After the return (drive idle) the press is saved to flash.
 *
 * In addition every sample goes in compact form (8 bytes) into a ring buffer that the
 * browser fetches during the press via GET /presse/roh. The browser builds the curve
 * from it with one point per motor step and stores the raw data itself (IndexedDB); the
 * Pico does no extra calculation for this.
 */
#pragma once

#include <Arduino.h>
#include "sitzungen.h"
#include "treiber/Antrieb.h"

constexpr float N_PER_GRAM = 0.00980665f;

bool pressStart(const char *source);          // false: a precondition is missing (message issued)
bool pressReady(char *reason, size_t n);        // preconditions met? otherwise a short reason
void pressStep();                            // from loop()
void pressEvent(const drive::Event &e); // PRESS_DONE / PRESS_ERROR
bool pressRunning();

// Live data of the running or last press (for /presse/status)
uint16_t          pressLiveCount();
const PressPoint *pressLivePoints();
float             pressLiveStartMm();
float             pressLivePointMm();
uint32_t          pressLiveId();                // changes with every new press

// ----- Raw data for the browser (GET /presse/roh) -----
// One sample, little-endian: t4 = time in 4 µs (wraps every 262 ms), load = counts above
// tare (int24), pos = bits 0..22 steps from startStep (signed), bit 23 = hold time.
struct RawSample {
  uint16_t t4;
  uint8_t  load[3];
  uint8_t  pos[3];
};
static_assert(sizeof(RawSample) == 8, "RawSample must be 8 bytes");
constexpr uint32_t RAW_N = 16384;                // power of two: approx. 8 s at 2000 SPS (128 KB RAM)

struct RawInfo {
  uint32_t id;              // counts up with every press started
  uint32_t count;          // samples of this press so far (= PressHeader::samples at the end)
  uint32_t t0;              // µs timestamp of the first sample
  int32_t  startStep;    // reference for pos
  float    spmm, absFactor, sps;   // steps/mm, |factor| (counts/g), data rate
  uint32_t nr;              // stored press number, 0 = not stored (yet)
  uint16_t batchId;             // batch in which it was stored
  bool     run;
};
RawInfo         pressRawInfo();
const RawSample *pressRawBuffer();               // RAW_N entries, index & (RAW_N - 1)
