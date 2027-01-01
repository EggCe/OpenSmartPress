/*
 * press_web.cpp - HTTP routes of the press page (core 0 only)
 *
 *   GET  /                        main page: seating, analysis, settings (pages/press.h)
 *   GET  /press/status?from=&id=&l=  JSON: readiness, drive, batch, live curve from point from, new log lines from l
 *   GET  /press/raw?id=&from=     binary: raw data of the running/last press from sample from (header 48 bytes + RawSample 8 bytes each)
 *   GET  /batches                 JSON: all batches, storage usage
 *   GET  /batch/index?id=         binary: PressHeader per press (128 bytes)
 *   GET  /batch/press?id=&nr=     binary: PressHeader + points
 *   GET  /batch/export?id=&f=&e=  CSV (Excel, ';' and decimal comma, force in e = N|kg|lbs) or JSON (always N)
 *   GET  /batch/archive?id=       batch archive (.wza, archive.h): all files of the batch, lossless
 *   POST /batch/import            body = batch archive (application/octet-stream) -> {"ok":1,"id":new}; 422 on error
 *   GET  /batch/extra?id=         JSON of the press page (load data, sorting, per press case/v0/CBTO), "{}" without a file
 *   POST /batch/extra?id=         body (text/plain) = new JSON object, <= BATCH_EXTRA_MAX; 409 while moving
 *   GET  /stiffness               last stiffness check (/steif.json, written by device.h), "{}" without a file
 *   POST /stiffness               body (text/plain) = JSON object of the check, <= STIFF_MAX; 409 while moving
 *   POST /batch   a=new|select|close|edit|delete|delete_press, id, name, note, nr
 *   POST /time    t = Unix time, tz = minutes east of UTC
 */
#include <WebServer.h>
#include <LittleFS.h>
#include <math.h>
#include "webserver.h"
#include "../config.h"
#include "../message.h"
#include "../settings.h"
#include "../adc.h"
#include "../archive.h"
#include "../filter.h"
#include "../version.h"
#include "../jobs.h"
#include "../motor.h"
#include "../press.h"
#include "../batches.h"
#include "../processing.h"
#include "../watchdog.h"
#include "pages/gz/press_gz.h"   // gzip version of pages/press.h (tools/pack_pages.py)

static WebServer *srv = nullptr;

// Number as JSON (NaN -> null)
static void jsonNumber(const char *name, float v, uint8_t decimals, bool comma = true) {
  if (isfinite(v)) jsonf("\"%s\":%.*f%s", name, decimals, (double)v, comma ? "," : "");
  else             jsonf("\"%s\":null%s", name, comma ? "," : "");
}

static uint16_t argId(const char *name) {
  return srv->hasArg(name) ? (uint16_t)strtoul(srv->arg(name).c_str(), nullptr, 10) : 0;
}

// For long responses: feed the watchdog, fetch samples and the press recording (webserver.cpp)
static void background() { webBackground(); }

// ===========================================================================
// Page and status
// ===========================================================================
static void webPressPage() {
  webSendPage("text/html; charset=utf-8", PRESS_HTML_GZ, PRESS_HTML_GZ_LENGTH);
}

static void webPressStatus() {
  const drive::Status s = drive::status();
  char reason[80] = "";
  const bool ready = pressReady(reason, sizeof(reason));
  const double spmm = (mot.stepsPerMm > 0.0f) ? mot.stepsPerMm : 1.0;
  const double absFactor = fabs((double)cfg.factor);

  jsonStart();
  jsonf("{\"t\":%lu,\"ready\":%u,\"reason\":\"%s\",\"state\":\"%s\",\"busy\":%u,\"alarm\":%u,",
        (unsigned long)millis(), ready ? 1u : 0u, reason, drive::stateText(s.state),
        drive::busy() ? 1u : 0u, s.alarm ? 1u : 0u);
  jsonf("\"fw\":\"%s\",\"fwd\":\"%s\",", FW_VERSION, fwDate());
  jsonf("\"ok\":%u,\"rate\":%g,\"cal\":%u,\"job\":%u,\"ref\":%u,\"sim\":%u,\"setup\":%u,",
        adsOk ? 1u : 0u, (double)ads.sampleRate(), (unsigned)cfg.calibrated, jobRunning() ? 1u : 0u,
        s.referenced ? 1u : 0u, motorSimulation() ? 1u : 0u, (unsigned)(cfg.setupFlags & (SETUP_DRIVE_CHECKED | SETUP_DONE)));
  jsonNumber("pos", mot.stepsPerMm > 0.0f ? (float)(s.position / spmm) : NAN, 3);
  jsonNumber("force", adsOk ? (float)(toGrams(filterMean()) * N_PER_GRAM) : NAN, 2);
  jsonNumber("load", (float)(s.loadCounts / absFactor * N_PER_GRAM), 2);
  jsonf("\"end\":{\"cur\":%u,", motorEndpointCurrent() ? 1u : 0u);
  jsonNumber("depth", mot.calValid ? (float)(mot.calDepth / spmm) : NAN, 3);
  jsonNumber("end", mot.calValid ? (float)(mot.calEnd / spmm) : NAN, 4);
  jsonNumber("force", mot.calValid ? mot.calForceG * N_PER_GRAM : NAN, 1, false);
  jsonf("},\"par\":{");
  jsonNumber("approach", pres.approachMm, 2);
  jsonNumber("vpress", pres.vPressMmS, 3);
  jsonNumber("vapproach", pres.vApproachMmS, 2);
  jsonNumber("vreturn", pres.vReturnMmS, 2);
  jsonNumber("calreturn", mot.calReturn100 * 0.01f, 2);
  jsonf("\"hold\":%lu,", (unsigned long)pres.holdMs);
  jsonNumber("compliance", motorCompliance(), 3);
  jsonf("\"diestop\":%u,", motorDieStopMode() ? 1u : 0u);
  jsonNumber("stopforce", pres.stopForceG * N_PER_GRAM, 2);
  jsonNumber("fmax", (float)(motorMaxForceG() * N_PER_GRAM), 1);
  jsonNumber("contact", mot.contactG * N_PER_GRAM, 2);
  jsonNumber("vjog", mot.vJogMmS, 2);
  jsonNumber("spmm", mot.stepsPerMm, 3, false);
  jsonf("},");
  {
    const SimSettings &se = motorSimSettings();
    jsonf("\"simp\":{\"tool\":%.2f,\"path\":%.2f,\"fmin\":%.0f,\"fmax\":%.0f,\"noise\":%.0f,\"crack\":%.1f,"
          "\"peak\":%.1f,\"pathmax\":%.1f},",
          (double)se.toolMm, (double)se.pathMm, (double)se.fminG, (double)se.fmaxG, (double)se.noiseG,
          (double)se.crackPercent, (double)se.peakPercent, (double)PRESS_PATH_MAX_MM);
  }

  if (batchActive()) {
    const BatchMeta &m = batchActiveMeta();
    jsonf("\"batch\":{\"id\":%u,\"name\":\"%s\",\"n\":%lu},", m.id, m.name, (unsigned long)batchActiveCount());
  } else {
    jsonf("\"batch\":null,");
  }
  uint32_t b, g;
  storageUsage(b, g);
  jsonf("\"storage\":{\"b\":%lu,\"g\":%lu},", (unsigned long)b, (unsigned long)g);

  // Live curve: new points from 'from'; from the beginning for a new press (id)
  const uint32_t id = pressLiveId();
  uint32_t from = srv->hasArg("from") ? strtoul(srv->arg("from").c_str(), nullptr, 10) : 0;
  if (!srv->hasArg("id") || strtoul(srv->arg("id").c_str(), nullptr, 10) != id) from = 0;
  const uint16_t n = pressLiveCount();
  if (from > n) from = 0;
  const RawInfo ri = pressRawInfo();
  jsonf("\"raw\":{\"id\":%lu,\"n\":%lu},", (unsigned long)ri.id, (unsigned long)ri.count);
  jsonf("\"press\":{\"running\":%u,\"id\":%lu,", pressRunning() ? 1u : 0u, (unsigned long)id);
  jsonNumber("s", pressLiveStartMm(), 5);
  jsonNumber("d", pressLivePointMm(), 6);
  jsonf("\"from\":%lu,\"p\":[", (unsigned long)from);
  const PressPoint *p = pressLivePoints();
  for (uint32_t i = from; i < n; i++) {
    if (p[i].force == POINT_EMPTY) jsonf("%snull", i == from ? "" : ",");
    else jsonf("%s%d", i == from ? "" : ",", (int)p[i].force);
    if ((i & 255) == 255) background();                  // up to 1984 points: empty buffers in between
  }
  jsonf("]},");

  // new log lines (as in /data)
  const uint32_t logPos = webLogPos;
  uint32_t logFrom = srv->hasArg("l") ? strtoul(srv->arg("l").c_str(), nullptr, 10) : UINT32_MAX;
  if (logFrom > logPos) logFrom = (logPos > 1500) ? logPos - 1500 : 0;
  if (logPos - logFrom > WEBLOG_SIZE) logFrom = logPos - WEBLOG_SIZE;
  uint32_t logTo = logPos;
  if (logTo - logFrom > 3000) logTo = logFrom + 3000;
  jsonf("\"ln\":%lu,\"log\":\"", (unsigned long)logTo);
  for (uint32_t i = logFrom; i < logTo; i++) jsonChar(webLog[i & (WEBLOG_SIZE - 1)]);
  jsonf("\"}");
  jsonEnd();
}

// Raw data: every sample of the running or last press. Header (48 bytes, little-endian):
//   0 magic "ROH1" | 4 id | 8 from | 12 n | 16 total | 20 t0 [µs] | 24 startStep (i32) | 28 spmm (f32)
//   32 |factor| (f32) | 36 batch (u16) | 38 running (u8) | 39 unused | 40 press number (0 = not stored)
//   44 SPS (f32), then n x RawSample. from > requested means: samples in between have been overwritten.
static constexpr uint32_t RAW_MAGIC = 0x31484F52UL;   // "ROH1"
static constexpr uint32_t RAW_MAX_REPLY = 2048;     // 16 KB per response

static void webPressRaw() {
  const RawInfo r = pressRawInfo();
  uint32_t from = srv->hasArg("from") ? strtoul(srv->arg("from").c_str(), nullptr, 10) : 0;
  if (!srv->hasArg("id") || strtoul(srv->arg("id").c_str(), nullptr, 10) != r.id) from = 0;
  if (from > r.count) from = 0;
  if (r.count - from > RAW_N) from = r.count - RAW_N;
  uint32_t n = r.count - from;
  if (n > RAW_MAX_REPLY) n = RAW_MAX_REPLY;

  uint8_t k[48];
  memset(k, 0, sizeof(k));
  auto u32 = [&](size_t o, uint32_t v) { memcpy(k + o, &v, 4); };
  auto f32 = [&](size_t o, float v) { memcpy(k + o, &v, 4); };
  u32(0, RAW_MAGIC); u32(4, r.id); u32(8, from); u32(12, n); u32(16, r.count); u32(20, r.t0);
  u32(24, (uint32_t)r.startStep); f32(28, r.spmm); f32(32, r.absFactor);
  memcpy(k + 36, &r.batchId, 2); k[38] = r.run ? 1 : 0; u32(40, r.nr); f32(44, r.sps);

  srv->sendHeader("Cache-Control", "no-store");
  srv->setContentLength(sizeof(k) + n * sizeof(RawSample));
  srv->send(200, "application/octet-stream", "");
  srv->sendContent((const char *)k, sizeof(k));
  const RawSample *p = pressRawBuffer();
  const uint32_t i = from & (RAW_N - 1);
  const uint32_t firstPart = min(n, RAW_N - i);                 // up to the end of the buffer, the rest from the front
  if (firstPart) srv->sendContent((const char *)&p[i], firstPart * sizeof(RawSample));
  if (n > firstPart) srv->sendContent((const char *)p, (n - firstPart) * sizeof(RawSample));
}

// ===========================================================================
// Batches
// ===========================================================================
struct ListCtx { bool first; };

static void listEntry(const BatchMeta &m, uint32_t count, void *ctx) {
  ListCtx *c = (ListCtx *)ctx;
  char t[20];
  timeText(m.created, t, sizeof(t));
  // et = creation time as Unix time: identifies the batch for returned extra data (companion), numbers change
  // on archive import
  jsonf("%s{\"id\":%u,\"name\":\"%s\",\"n\":%lu,\"created\":\"%s\",\"et\":%lu,\"note\":\"", c->first ? "" : ",", m.id,
        m.name, (unsigned long)count, t, (unsigned long)m.created);
  for (const char *q = m.comment; *q; q++) jsonChar(*q);
  jsonf("\"}");
  c->first = false;
}

static void webBatches() {
  uint32_t b, g;
  storageUsage(b, g);
  jsonStart();
  jsonf("{\"active\":%u,\"storage\":{\"b\":%lu,\"g\":%lu},\"list\":[", batchActive(), (unsigned long)b, (unsigned long)g);
  ListCtx c{true};
  listBatches(listEntry, &c);
  jsonf("]}");
  jsonEnd();
}

static void sendFile(const char *path) {
  File f = LittleFS.open(path, "r");
  srv->sendHeader("Cache-Control", "no-store");
  if (!f) { srv->send(200, "application/octet-stream", ""); return; }   // empty = no presses yet
  srv->streamFile(f, "application/octet-stream");
  f.close();
}

static void webBatchIndex() {
  char p[40];
  batchPath(p, sizeof(p), argId("id"), "index.bin");
  sendFile(p);
}

static void webSinglePress() {
  char p[40];
  pressPath(p, sizeof(p), argId("id"), srv->hasArg("nr") ? strtoul(srv->arg("nr").c_str(), nullptr, 10) : 0);
  if (!LittleFS.exists(p)) { srv->send(404, "text/plain", "Press not found"); return; }
  sendFile(p);
}

static void webBatchAction() {
  if (!webWriteAllowed()) return;
  const String a = srv->arg("a");
  const uint16_t id = argId("id");
  bool ok = false;
  if (pressRunning() || drive::busy()) {
    msg.println(F("# Drive moving - change batches only at standstill."));
  } else if (a == "new") {
    ok = batchNew(srv->arg("name").c_str(), srv->arg("note").c_str()) != 0;
  } else if (a == "select") {
    ok = batchSelect(id);
  } else if (a == "close") {
    batchClose();
    ok = true;
  } else if (a == "edit") {
    ok = batchEdit(id, srv->arg("name").c_str(), srv->hasArg("note") ? srv->arg("note").c_str() : nullptr);
  } else if (a == "delete") {
    ok = batchDelete(id);
  } else if (a == "delete_press") {
    ok = batchDeletePress(id, strtoul(srv->arg("nr").c_str(), nullptr, 10));
  }
  srv->send(200, "application/json", ok ? "{\"ok\":1}" : "{\"ok\":0}");
}

// Forward zusatz.json of a batch raw (the response must have been started, jsonStart)
static void streamExtra(uint16_t id) {
  char p[40];
  batchPath(p, sizeof(p), id, "zusatz.json");
  File f = LittleFS.open(p, "r");
  if (!f || f.size() < 2) { if (f) f.close(); jsonf("{}"); return; }
  jsonFlush();
  char buf[512];
  for (;;) {
    const int n = f.read((uint8_t *)buf, sizeof(buf));
    if (n <= 0) break;
    srv->sendContent(buf, (size_t)n);
    background();
  }
  f.close();
}

static void webReadExtra() {
  const uint16_t id = argId("id");
  BatchMeta m;
  uint32_t count;
  if (!batchReadMeta(id, m, count)) { srv->send(404, "text/plain", "Batch not found"); return; }
  jsonStart();
  streamExtra(id);
  jsonEnd();
}

static void webWriteExtra() {
  if (!webWriteAllowed()) return;
  if (pressRunning() || drive::busy()) { srv->send(409, "text/plain", "Drive moving"); return; }
  const String &d = srv->arg("plain");
  if (d.length() > BATCH_EXTRA_MAX) { srv->send(413, "text/plain", "too large"); return; }
  const bool ok = batchWriteExtra(argId("id"), d.c_str(), d.length());
  srv->send(ok ? 200 : 500, "application/json", ok ? "{\"ok\":1}" : "{\"ok\":0}");
}

// Stiffness check (page Scale & drive): result and points, so that agents (MCP) can read them too
static void webReadStiffness() {
  File f = LittleFS.open(STIFF_FILE, "r");
  srv->sendHeader("Cache-Control", "no-store");
  if (!f || f.size() < 2) { if (f) f.close(); srv->send(200, "application/json", "{}"); return; }
  srv->streamFile(f, "application/json");
  f.close();
}

static void webWriteStiffness() {
  if (!webWriteAllowed()) return;
  if (pressRunning() || drive::busy()) { srv->send(409, "text/plain", "Drive moving"); return; }
  const String &d = srv->arg("plain");
  if (d.length() > STIFF_MAX) { srv->send(413, "text/plain", "too large"); return; }
  const bool ok = writeStiffness(d.c_str(), d.length());
  srv->send(ok ? 200 : 500, "application/json", ok ? "{\"ok\":1}" : "{\"ok\":0}");
}

static void webTime() {
  if (!webWriteAllowed()) return;
  timeSet(strtoul(srv->arg("t").c_str(), nullptr, 10), (int32_t)strtol(srv->arg("tz").c_str(), nullptr, 10));
  srv->send(200, "text/plain", "ok");
}

// ===========================================================================
// Export
// ===========================================================================
// Number with a decimal comma for Excel (NaN -> empty)
static const char *decimalComma(char *buf, size_t n, float v, uint8_t decimals) {
  if (!isfinite(v)) { buf[0] = '\0'; return buf; }
  snprintf(buf, n, "%.*f", decimals, (double)v);
  for (char *c = buf; *c; c++) if (*c == '.') *c = ',';
  return buf;
}

static const char *statusText(uint8_t s) {
  return s == PRESS_OK ? "OK" : s == PRESS_APPROACH_FORCE ? "force during approach" : s == PRESS_DELETED ? "deleted" : s == PRESS_NOT_SEATED ? "not seated" : "aborted";
}

// Read all presses of a batch one after another
static bool readHeader(File &ix, PressHeader &k) {
  return ix.read((uint8_t *)&k, sizeof(k)) == sizeof(k) && k.magic == PRESS_MAGIC;
}

// Read the points of a press and call cb for each point
static void readPoints(uint16_t id, const PressHeader &k, void (*cb)(const PressHeader &k, uint16_t i, const PressPoint &p)) {
  char pf[40];
  pressPath(pf, sizeof(pf), id, k.nr);
  File f = LittleFS.open(pf, "r");
  if (!f) return;
  f.seek(sizeof(PressHeader));
  PressPoint buf[64];
  uint16_t i = 0;
  while (i < k.points) {
    const uint16_t m = (uint16_t)min<uint32_t>(64u, (uint32_t)(k.points - i));
    const size_t bytes = m * sizeof(PressPoint);
    if ((size_t)f.read((uint8_t *)buf, bytes) != bytes) break;
    for (uint16_t j = 0; j < m; j++, i++) cb(k, i, buf[j]);
    if ((i & 255) == 0) background();
  }
  f.close();
}

static bool exportJsonFirst = true;

// Force unit of the CSV export (always stored in N)
static float       csvFactor  = 1.0f;     // units per N
static const char *csvUnit = "N";
static uint8_t     csvDecimals = 2;

static void setCsvUnit(const String &e) {
  if (e == "kg")       { csvFactor = 1.0f / 9.80665f;   csvUnit = "kg";  csvDecimals = 3; }
  else if (e == "lbs") { csvFactor = 1.0f / 4.4482216f; csvUnit = "lbs"; csvDecimals = 3; }
  else                 { csvFactor = 1.0f;              csvUnit = "N";   csvDecimals = 2; }
}

// Force (stored in N) in the export unit
static const char *forceDecimal(char *buf, size_t n, float vN, uint8_t extra = 0) {
  return decimalComma(buf, n, vN * csvFactor, (uint8_t)(csvDecimals + extra));
}

static void csvPoint(const PressHeader &k, uint16_t i, const PressPoint &p) {
  if (p.force == POINT_EMPTY) return;
  char a[16], b[16];
  jsonf("%lu;%s;%s;%u\r\n", (unsigned long)k.nr, decimalComma(a, sizeof(a), k.startMm + i * k.pointMm, 4),
        forceDecimal(b, sizeof(b), p.force * FORCE_N_PER_STEP), p.tMs);
}

static void jsonPoint(const PressHeader &k, uint16_t i, const PressPoint &p) {
  if (p.force == POINT_EMPTY) return;
  jsonf("%s[%.4f,%.2f,%u]", exportJsonFirst ? "" : ",", (double)(k.startMm + i * k.pointMm),
        (double)(p.force * FORCE_N_PER_STEP), p.tMs);
  exportJsonFirst = false;
}

static void webExport() {
  const uint16_t id = argId("id");
  const bool csv = srv->arg("f") != "json";
  BatchMeta m;
  uint32_t count;
  if (!batchReadMeta(id, m, count)) { srv->send(404, "text/plain", "Batch not found"); return; }
  if (pressRunning() || drive::busy()) { srv->send(409, "text/plain", "Drive moving - export only at standstill"); return; }

  char ix[40];
  batchPath(ix, sizeof(ix), id, "index.bin");
  char file[80];
  snprintf(file, sizeof(file), "attachment; filename=\"batch_%04u.%s\"", id, csv ? "csv" : "json");
  srv->sendHeader("Content-Disposition", file);
  jsonStart(csv ? "text/csv; charset=utf-8" : "application/json");

  char firstPart[20], now[20];
  timeText(m.created, firstPart, sizeof(firstPart));
  timeText(timeNow(), now, sizeof(now));
  PressHeader k;

  if (csv) {
    setCsvUnit(srv->arg("e"));
    const char *E = csvUnit;
    jsonf("\xEF\xBB\xBF");                               // BOM: Excel recognises UTF-8
    jsonf("Batch;%u;%s\r\n", m.id, m.name);
    jsonf("Note;%s\r\n", m.comment);
    jsonf("Created;%s\r\nExported;%s\r\nPresses;%lu\r\n\r\n", firstPart, now, (unsigned long)batchValidCount(id));
    jsonf("No.;Time;Status;End reason;Contact [mm];End point [mm];Press depth [mm];Fmax [%s];Path at Fmax [mm];", E);
    jsonf("Fend [%s];Fhold [%s];Fmean [%s];Sigma [%s];Fmin [%s];Range [%s];", E, E, E, E, E, E);
    jsonf("Work [J];Press time [s];Cycle time [s];Samples;Lost;Press speed [mm/s];Hold time [ms];Simulation\r\n");
    File f = LittleFS.open(ix, "r");
    while (f && readHeader(f, k)) {
      if (k.status == PRESS_DELETED) continue;        // do not export deleted presses
      char t[20], v[12][16];
      timeText(k.timestamp, t, sizeof(t));
      jsonf("%lu;%s;%s;%s;", (unsigned long)k.nr, t, statusText(k.status), drive::stopText((drive::StopReason)k.endReason));
      jsonf("%s;%s;%s;%s;%s;%s;", decimalComma(v[0], 16, k.contactMm, 4), decimalComma(v[1], 16, k.endMm, 4), decimalComma(v[2], 16, k.depthMm, 4),
            forceDecimal(v[3], 16, k.fmaxN), decimalComma(v[4], 16, k.fmaxMm, 4), forceDecimal(v[5], 16, k.fendN));
      jsonf("%s;%s;%s;%s;%s;%s;", forceDecimal(v[6], 16, k.fholdN), forceDecimal(v[7], 16, k.fmeanN), forceDecimal(v[8], 16, k.fsigmaN, 1),
            forceDecimal(v[9], 16, k.fminN), forceDecimal(v[10], 16, k.frangeN), decimalComma(v[11], 16, k.workJ, 4));
      jsonf("%s;%s;%lu;%lu;%s;%lu;%s\r\n", decimalComma(v[0], 16, k.pressTimeS, 3), decimalComma(v[1], 16, k.cycleTimeS, 2),
            (unsigned long)k.samples, (unsigned long)k.lost, decimalComma(v[2], 16, k.vPressMmS, 3), (unsigned long)k.holdMs,
            k.simulated ? "yes" : "");
    }
    if (f) f.close();
    background();
    jsonf("\r\nNo.;Path [mm];Force [%s];Time [ms]\r\n", E);
    f = LittleFS.open(ix, "r");
    while (f && readHeader(f, k)) { if (k.status != PRESS_DELETED) readPoints(id, k, csvPoint); background(); }
    if (f) f.close();
  } else {
    // jsonf sends at most 255 characters per call: name and note separately
    jsonf("{\"format\":\"opensmartpress-batch\",\"version\":2,\"batch\":{\"id\":%u,\"name\":\"%s\",", m.id, m.name);
    jsonf("\"note\":\"%s\",", m.comment);
    jsonf("\"created\":%lu,\"exported\":%lu,\"extra\":", (unsigned long)m.created, (unsigned long)timeNow());
    streamExtra(id);                                   // load data, sorting, case/v0/CBTO of the press page
    jsonf("},\"presses\":[");
    File f = LittleFS.open(ix, "r");
    bool first = true;
    while (f && readHeader(f, k)) {
      if (k.status == PRESS_DELETED) continue;
      jsonf("%s{\"nr\":%lu,\"time\":%lu,\"status\":\"%s\",\"end_reason\":\"%s\",\"contact\":%u,\"simulated\":%u,",
            first ? "" : ",", (unsigned long)k.nr, (unsigned long)k.timestamp, statusText(k.status),
            drive::stopText((drive::StopReason)k.endReason), k.contact, k.simulated);
      jsonNumber("contactMm", k.contactMm, 4); jsonNumber("endMm", k.endMm, 4); jsonNumber("depthMm", k.depthMm, 4);
      jsonNumber("fmaxN", k.fmaxN, 2); jsonNumber("fmaxMm", k.fmaxMm, 4); jsonNumber("fendN", k.fendN, 2);
      jsonNumber("fholdN", k.fholdN, 2); jsonNumber("fmeanN", k.fmeanN, 2); jsonNumber("fsigmaN", k.fsigmaN, 3);
      jsonNumber("fminN", k.fminN, 2); jsonNumber("frangeN", k.frangeN, 2); jsonNumber("workJ", k.workJ, 4);
      jsonNumber("pressTimeS", k.pressTimeS, 3); jsonNumber("cycleTimeS", k.cycleTimeS, 2);
      jsonf("\"samples\":%lu,\"lost\":%lu,", (unsigned long)k.samples, (unsigned long)k.lost);
      jsonf("\"settings\":{\"tare\":%.1f,\"factor\":%.6f,\"stepsPerMm\":%.3f,\"sps\":%g,\"calDepth\":%ld,",
            (double)k.tare, (double)k.factor, (double)k.stepsPerMm, (double)k.sps, (long)k.calDepth);
      jsonf("\"calEnd\":%ld,\"vPressMmS\":%.3f,\"approachMm\":%.2f,\"holdMs\":%lu},\"points\":[",
            (long)k.calEnd, (double)k.vPressMmS, (double)k.approachMm, (unsigned long)k.holdMs);
      exportJsonFirst = true;
      readPoints(id, k, jsonPoint);
      jsonf("]}");
      first = false;
      background();
    }
    if (f) f.close();
    jsonf("]}");
  }
  jsonEnd();
}

// ===========================================================================
// Batch archive (.wza, layout in archive.h): lossless backup that can be restored on this or another
// Pico. Export only reads, import writes to flash piece by piece.
// ===========================================================================
struct ArchiveExport {
  uint16_t id;
  uint32_t sum;       // sum of the file sizes
  bool     error;
};

static void countArchiveFile(const char *, uint32_t size, void *ctx) {
  ((ArchiveExport *)ctx)->sum += size;
}

// Send a file as an archive entry: name, size, content, CRC-32
static void sendArchiveFile(const char *name, uint32_t size, void *ctx) {
  ArchiveExport *e = (ArchiveExport *)ctx;
  if (e->error) return;
  uint8_t header[ARCHIVE_ENTRY];
  archiveWriteEntry(header, name, size);
  srv->sendContent((const char *)header, sizeof(header));
  static uint8_t buf[1024];
  char p[40];
  batchPath(p, sizeof(p), e->id, name);
  File f = LittleFS.open(p, "r");
  uint32_t crc = CRC32_START, remaining = size;
  while (f && remaining) {
    const int n = f.read(buf, min<uint32_t>(remaining, sizeof(buf)));
    if (n <= 0) break;
    crc = crc32Update(crc, buf, (size_t)n);
    srv->sendContent((const char *)buf, (size_t)n);
    remaining -= (uint32_t)n;
    background();
  }
  if (f) f.close();
  if (remaining) { e->error = true; return; }                 // file shorter than counted: download incomplete
  uint8_t c[4];
  archivePutU32(c, crc ^ CRC32_START);
  srv->sendContent((const char *)c, sizeof(c));
}

static void webArchive() {
  ArchiveExport e{argId("id"), 0, false};
  if (pressRunning() || drive::busy()) { srv->send(409, "text/plain", "Drive moving - export only at standstill"); return; }
  const uint16_t files = batchArchiveFiles(e.id, countArchiveFile, &e);
  if (!files) { srv->send(404, "text/plain", "Batch not found"); return; }

  char file[80];
  snprintf(file, sizeof(file), "attachment; filename=\"batch_%04u.wza\"", e.id);
  srv->sendHeader("Content-Disposition", file);
  srv->sendHeader("Cache-Control", "no-store");
  srv->setContentLength(ARCHIVE_HEADER + (size_t)files * (ARCHIVE_ENTRY + 4) + e.sum);
  srv->send(200, "application/octet-stream", "");
  uint8_t k[ARCHIVE_HEADER];
  archiveWriteHeader(k, e.id, files, e.sum);
  srv->sendContent((const char *)k, sizeof(k));
  batchArchiveFiles(e.id, sendArchiveFile, &e);
  if (e.error) {
    msg.printf("# ERROR: archive of batch %u incomplete (file not readable).\n", e.id);
    srv->client().stop();                                 // the browser reports the download as failed
  }
}

// Import: the body (application/octet-stream) arrives piece by piece in the raw handler, then webImport()
static bool     importAccepted = false;
static uint16_t importNew = 0;

static void webImportData() {
  HTTPRaw &r = srv->raw();
  if (r.status == RAW_START) {
    importNew = 0;
    // Only check the header here; webImport() sends the 403 response
    const bool allowed = srv->method() == HTTP_POST && srv->header("X-OpenSmartPress") == "1";
    if (allowed && (pressRunning() || drive::busy())) msg.println(F("# Drive moving - import only at standstill."));
    importAccepted = allowed && !pressRunning() && !drive::busy() && batchImportStart();
    if (importAccepted) msg.println(F("# Importing a batch archive ..."));
  } else if (r.status == RAW_WRITE) {
    if (importAccepted) batchImportData(r.buf, r.currentSize);
    background();                                        // 2 MB over WLAN take longer than the watchdog
  } else if (r.status == RAW_END) {
    if (importAccepted) importNew = batchImportEnd(false);
    importAccepted = false;
  } else if (r.status == RAW_ABORTED) {
    if (importAccepted) batchImportEnd(true);
    importAccepted = false;
  }
}

static void webImport() {
  if (!webWriteAllowed()) return;
  char a[32];
  snprintf(a, sizeof(a), "{\"ok\":%u,\"id\":%u}", importNew ? 1u : 0u, importNew);
  srv->send(importNew ? 200 : 422, "application/json", a);
  importNew = 0;
}

// ===========================================================================
void pressWebRoutes() {
  srv = &webServer();
  srv->on("/", HTTP_GET, webPressPage);          // main page (seating, analysis, settings)
  webRedirect("/presse", "/");                   // former address, for bookmarks
  srv->on("/press/status", HTTP_GET, webPressStatus);
  srv->on("/press/raw", HTTP_GET, webPressRaw);
  srv->on("/batches", HTTP_GET, webBatches);
  srv->on("/batch/index", HTTP_GET, webBatchIndex);
  srv->on("/batch/press", HTTP_GET, webSinglePress);
  srv->on("/batch/export", HTTP_GET, webExport);
  srv->on("/batch/archive", HTTP_GET, webArchive);
  srv->on("/batch/import", HTTP_POST, webImport, webImportData);
  srv->on("/batch/extra", HTTP_GET, webReadExtra);
  srv->on("/batch/extra", HTTP_POST, webWriteExtra);
  srv->on("/batch", HTTP_POST, webBatchAction);
  srv->on("/stiffness", HTTP_GET, webReadStiffness);
  srv->on("/stiffness", HTTP_POST, webWriteStiffness);
  srv->on("/time", HTTP_POST, webTime);
}
