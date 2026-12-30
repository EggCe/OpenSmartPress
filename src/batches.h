/*
 * batches.h - Batches and presses in flash (LittleFS, core 0 only)
 *
 * Layout in the file system:
 *   /aktiv              number of the active batch (text)
 *   /s/<id>/meta.bin    BatchMeta
 *   /s/<id>/index.bin   PressHeader of every press, one after another (fast overview)
 *   /s/<id>/pNNNN.bin   PressHeader + points of one press (<= 8 KB = two flash blocks)
 *   /s/<id>/import.lauf only during an import (.wza archive); if it is still there at start, the folder is removed
 *   /s/<id>/zusatz.json data of the press page (load data, sorting, per press case/v0/CBTO), JSON object
 *                       <= BATCH_EXTRA_MAX bytes; the Pico stores it unchanged (only the frame { } is checked)
 *   /steif.json         last stiffness check (page Scale & drive), JSON object <= STIFF_MAX bytes, stored unchanged
 *                       (layout: README, section on the stiffness check); read by the MCP diagnosis
 *
 * Deleted press: the index entry stays as a tombstone (status = PRESS_DELETED, points = 0), the file
 * pNNNN.bin is removed. Entry i therefore stays press i+1, numbers are never reused
 * (new number = number of entries + 1), and page/export skip the entry.
 *
 * Writing flash stops core 1 (ADC interrupt and step counting!). All writing
 * functions therefore refuse while the drive is moving.
 *
 * The binary format (little-endian) is read by the press page (web/pages/press.h) with a
 * DataView - follow up changes there and increase PRESS_VERSION.
 */
#pragma once

#include <Arduino.h>

constexpr uint16_t PRESS_POINTS_MAX = 1984;     // header + points fit into two 4 KB blocks (128 + 1984 * 4 = 8064 bytes)
constexpr float    FORCE_N_PER_STEP = 0.02f;    // resolution of the stored curve
constexpr int16_t  POINT_EMPTY        = INT16_MIN; // path section without a sample
constexpr uint32_t PRESS_MAGIC       = 0x314B5250UL;   // "PRK1"
constexpr uint16_t PRESS_VERSION     = 1;
constexpr size_t   BATCH_EXTRA_MAX = 16384;   // zusatz.json; the request is held twice in the heap while it is received

enum PressStatus : uint8_t {
  PRESS_OK = 0,           // pressed to the endpoint or maximum force and returned
  PRESS_ABORTED = 1,      // aborted (stop, button, alarm, samples)
  PRESS_APPROACH_FORCE = 2, // maximum force already in the rapid move (approach point too low?)
  PRESS_DELETED = 3,     // deleted: only a tombstone in the index, curve removed
  PRESS_NOT_SEATED = 4   // 'mp diestop 1': ended without a detected die stop, returned normally
};

// Header of a press (128 bytes). Paths in mm relative to the tool endpoint (+ = deeper).
struct PressHeader {
  uint32_t magic;
  uint16_t version;
  uint16_t points;          // number of points in the file
  uint32_t nr;              // running number in the batch (from 1)
  uint32_t timestamp;            // Unix time (0 = unknown)
  uint8_t  endReason;        // drive::StopReason at the end of pressing
  uint8_t  status;          // PressStatus
  uint8_t  contact;         // 1 = contact detected
  uint8_t  simulated;       // 1 = simulation without a motor (force calculated)
  float    startMm;         // path of point 0 (middle of the section)
  float    pointMm;         // path per point
  float    contactMm, endMm, depthMm;
  float    fmaxN, fmaxMm, fendN, fholdN;
  float    fmeanN, fsigmaN, fminN, frangeN;   // from contact to endpoint
  float    workJ, pressTimeS, cycleTimeS;
  uint32_t samples, lost;
  // Settings during the press
  float    tare, factor, stepsPerMm, sps;
  int32_t  calDepth, calEnd;
  float    vPressMmS, approachMm;
  uint32_t holdMs;
};
static_assert(sizeof(PressHeader) == 128, "PressHeader must be 128 bytes");
// The press page reads these offsets with a DataView (kopf() in web/pages/press.h)
static_assert(offsetof(PressHeader, points) == 6 && offsetof(PressHeader, nr) == 8 &&
              offsetof(PressHeader, timestamp) == 12 && offsetof(PressHeader, endReason) == 16 &&
              offsetof(PressHeader, status) == 17 && offsetof(PressHeader, contact) == 18 &&
              offsetof(PressHeader, simulated) == 19 && offsetof(PressHeader, startMm) == 20 &&
              offsetof(PressHeader, pointMm) == 24 && offsetof(PressHeader, contactMm) == 28 &&
              offsetof(PressHeader, endMm) == 32 && offsetof(PressHeader, depthMm) == 36 &&
              offsetof(PressHeader, fmaxN) == 40 && offsetof(PressHeader, fmaxMm) == 44 &&
              offsetof(PressHeader, fendN) == 48 && offsetof(PressHeader, fholdN) == 52 &&
              offsetof(PressHeader, fmeanN) == 56 && offsetof(PressHeader, fsigmaN) == 60 &&
              offsetof(PressHeader, fminN) == 64 && offsetof(PressHeader, frangeN) == 68 &&
              offsetof(PressHeader, workJ) == 72 && offsetof(PressHeader, pressTimeS) == 76 &&
              offsetof(PressHeader, cycleTimeS) == 80 && offsetof(PressHeader, samples) == 84 &&
              offsetof(PressHeader, lost) == 88 && offsetof(PressHeader, sps) == 104 &&
              offsetof(PressHeader, vPressMmS) == 116 && offsetof(PressHeader, approachMm) == 120 &&
              offsetof(PressHeader, holdMs) == 124,
              "PressHeader offsets no longer match kopf() in web/pages/press.h");

struct PressPoint {
  int16_t  force;           // in FORCE_N_PER_STEP, POINT_EMPTY = no value
  uint16_t tMs;             // time since the start of pressing
};
static_assert(sizeof(PressPoint) == 4, "PressPoint must be 4 bytes");
static_assert(sizeof(PressHeader) + PRESS_POINTS_MAX * sizeof(PressPoint) <= 8192,
              "a press file must fit into two 4 KB flash blocks");

struct BatchMeta {
  uint32_t magic;
  uint16_t version;
  uint16_t id;
  uint32_t created;        // Unix time (0 = unknown)
  char     name[48];
  char     comment[96];
};

// ----- Start, clock -----
bool     batchesStart();                      // mount LittleFS, load the active batch
bool     filesystemOk();                         // LittleFS mounted
void     timeSet(uint32_t unix, int32_t tzMinutes);   // from the browser
uint32_t timeNow();                             // Unix time, 0 = unknown
int32_t  timeZoneMinutes();
void     timeText(uint32_t unix, char *buf, size_t n);  // "2026-11-14 09:30" (local time) or "-"

// ----- Active batch -----
uint16_t           batchActive();                // 0 = none
const BatchMeta &batchActiveMeta();
uint32_t           batchActiveCount();          // index entries of the active batch (including deleted ones)
bool batchSavePress(PressHeader &k, const PressPoint *points, uint16_t n);  // sets k.nr

// ----- Management (returns false: message already issued) -----
uint16_t batchNew(const char *name, const char *comment);   // creates and activates, 0 = error
bool     batchSelect(uint16_t id);
void     batchClose();
bool     batchEdit(uint16_t id, const char *name, const char *comment);
bool     batchDelete(uint16_t id);
bool     batchDeletePress(uint16_t id, uint32_t nr);   // mark a press as deleted, remove the curve
uint32_t batchValidCount(uint16_t id);                 // presses without the deleted ones
// Replace zusatz.json (atomically via zusatz.neu); data must be a JSON object, n <= BATCH_EXTRA_MAX
bool     batchWriteExtra(uint16_t id, const char *data, size_t n);
// Replace the result of the stiffness check (/steif.json), atomically via /steif.neu; data = JSON object <= STIFF_MAX
constexpr size_t STIFF_MAX = 12288;               // approx. 200 points; the request is held twice in the heap while it is received
constexpr char   STIFF_FILE[] = "/steif.json";
bool     writeStiffness(const char *data, size_t n);
bool     batchReadMeta(uint16_t id, BatchMeta &m, uint32_t &count);   // count = index entries
// All batches (ascending by id); count = presses without the deleted ones
void     listBatches(void (*cb)(const BatchMeta &m, uint32_t count, void *ctx), void *ctx);
void     storageUsage(uint32_t &used, uint32_t &total);
bool     storageEnoughForPress();
void     batchPath(char *buf, size_t n, uint16_t id, const char *file);   // "/s/0007/<file>"
void     pressPath(char *buf, size_t n, uint16_t id, uint32_t nr);         // "/s/0007/p0012.bin"
void     batchesInfo();                         // command 'batch'

// ----- Batch archive (.wza, layout in archive.h) -----
// Files of the batch folder for the archive (meta.bin first); returns the count, 0 = no such batch
uint16_t batchArchiveFiles(uint16_t id, void (*cb)(const char *name, uint32_t size, void *ctx), void *ctx);
// Piecewise import: start, data (false = error, just discard the rest), end -> new number, 0 = error
// (message already issued, half-written folder removed). The old number is kept if it is free.
bool     batchImportStart();
bool     batchImportData(const uint8_t *p, size_t n);
uint16_t batchImportEnd(bool aborted);
