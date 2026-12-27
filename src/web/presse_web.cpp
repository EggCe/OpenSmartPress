/*
 * presse_web.cpp - HTTP routes of the press page (core 0 only)
 *
 *   GET  / and /presse              main page: seating, evaluation, settings (seiten/presse.h)
 *   GET  /presse/status?ab=&id=&l=  JSON: readiness, drive, batch, live curve from point ab, new log lines from l
 *   GET  /presse/roh?id=&ab=        binary: raw data of the running/last press from sample ab (header 48 bytes + RawSample 8 bytes each)
 *   GET  /sitzungen                 JSON: all batches, storage usage
 *   GET  /sitzung/index?id=         binary: PressHeader per press (128 bytes)
 *   GET  /sitzung/presse?id=&nr=    binary: PressHeader + points
 *   GET  /sitzung/export?id=&f=&e=  CSV (Excel, ';' and decimal comma, force in e = N|kg|lbs) or JSON (always N)
 *   GET  /sitzung/archiv?id=        batch archive (.wza, archiv.h): all files of the batch, lossless
 *   POST /sitzung/import            body = batch archive (application/octet-stream) -> {"ok":1,"id":new}; 422 on error
 *   GET  /sitzung/zusatz?id=        JSON of the press page (load data, sorting, per press case/v0/CBTO), "{}" without a file
 *   POST /sitzung/zusatz?id=        body (text/plain) = new JSON object, <= BATCH_EXTRA_MAX; 409 while moving
 *   GET  /steifigkeit               last stiffness check (/steif.json, written by webui.h), "{}" without a file
 *   POST /steifigkeit               body (text/plain) = JSON object of the check, <= STIFF_MAX; 409 while moving
 *   POST /sitzung  a=neu|wahl|zu|aendern|loeschen|presse_loeschen, id, name, notiz, nr
 *   POST /zeit     t = Unix time, tz = minutes east of UTC
 */
#include <WebServer.h>
#include <LittleFS.h>
#include <math.h>
#include "webserver.h"
#include "../konfig.h"
#include "../meldung.h"
#include "../einstellungen.h"
#include "../adc.h"
#include "../archiv.h"
#include "../filter.h"
#include "../version.h"
#include "../auftraege.h"
#include "../motor.h"
#include "../presse.h"
#include "../sitzungen.h"
#include "../verarbeitung.h"
#include "../watchdog.h"
#include "seiten/gz/presse_gz.h"   // gzip version of seiten/presse.h (tools/seiten_packen.py)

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
  webSendPage("text/html; charset=utf-8", PRESSE_HTML_GZ, PRESSE_HTML_GZ_LAENGE);
}

static void webPressStatus() {
  const drive::Status s = drive::status();
  char reason[80] = "";
  const bool ready = pressReady(reason, sizeof(reason));
  const double spmm = (mot.stepsPerMm > 0.0f) ? mot.stepsPerMm : 1.0;
  const double absFactor = fabs((double)cfg.factor);

  jsonStart();
  jsonf("{\"t\":%lu,\"bereit\":%u,\"grund\":\"%s\",\"zust\":\"%s\",\"bes\":%u,\"alarm\":%u,",
        (unsigned long)millis(), ready ? 1u : 0u, reason, drive::stateText(s.state),
        drive::busy() ? 1u : 0u, s.alarm ? 1u : 0u);
  jsonf("\"fw\":\"%s\",\"fwd\":\"%s\",", FW_VERSION, fwDate());
  jsonf("\"ok\":%u,\"rate\":%g,\"kal\":%u,\"auftrag\":%u,\"ref\":%u,\"sim\":%u,\"einr\":%u,",
        adsOk ? 1u : 0u, (double)ads.sampleRate(), (unsigned)cfg.calibrated, jobRunning() ? 1u : 0u,
        s.referenced ? 1u : 0u, motorSimulation() ? 1u : 0u, (unsigned)cfg.setupFlags);
  jsonNumber("pos", mot.stepsPerMm > 0.0f ? (float)(s.position / spmm) : NAN, 3);
  jsonNumber("kraft", adsOk ? (float)(toGrams(filterMean()) * N_PER_GRAM) : NAN, 2);
  jsonNumber("last", (float)(s.loadCounts / absFactor * N_PER_GRAM), 2);
  jsonf("\"end\":{\"akt\":%u,", motorEndpointCurrent() ? 1u : 0u);
  jsonNumber("tiefe", mot.calValid ? (float)(mot.calDepth / spmm) : NAN, 3);
  jsonNumber("ende", mot.calValid ? (float)(mot.calEnd / spmm) : NAN, 4);
  jsonNumber("kraft", mot.calValid ? mot.calForceG * N_PER_GRAM : NAN, 1, false);
  jsonf("},\"par\":{");
  jsonNumber("anfahrt", pres.approachMm, 2);
  jsonNumber("vpress", pres.vPressMmS, 3);
  jsonNumber("vanfahrt", pres.vApproachMmS, 2);
  jsonNumber("vrueck", pres.vReturnMmS, 2);
  jsonNumber("kalrueck", mot.calReturn100 * 0.01f, 2);
  jsonf("\"halt\":%lu,", (unsigned long)pres.holdMs);
  jsonNumber("nachg", motorCompliance(), 3);
  jsonNumber("fmax", (float)(motorMaxForceG() * N_PER_GRAM), 1);
  jsonNumber("kontakt", mot.contactG * N_PER_GRAM, 2);
  jsonNumber("vfahrt", mot.vJogMmS, 2);
  jsonNumber("spmm", mot.stepsPerMm, 3, false);
  jsonf("},");
  {
    const SimSettings &se = motorSimSettings();
    jsonf("\"simp\":{\"werkzeug\":%.2f,\"weg\":%.2f,\"fmin\":%.0f,\"fmax\":%.0f,\"rauschen\":%.0f,\"riss\":%.1f,"
          "\"spitze\":%.1f,\"wegmax\":%.1f},",
          (double)se.toolMm, (double)se.pathMm, (double)se.fminG, (double)se.fmaxG, (double)se.noiseG,
          (double)se.crackPercent, (double)se.peakPercent, (double)PRESS_PATH_MAX_MM);
  }

  if (batchActive()) {
    const BatchMeta &m = batchActiveMeta();
    jsonf("\"sit\":{\"id\":%u,\"name\":\"%s\",\"n\":%lu},", m.id, m.name, (unsigned long)batchActiveCount());
  } else {
    jsonf("\"sit\":null,");
  }
  uint32_t b, g;
  storageUsage(b, g);
  jsonf("\"sp\":{\"b\":%lu,\"g\":%lu},", (unsigned long)b, (unsigned long)g);

  // Live curve: new points from 'ab'; from the beginning for a new press (id)
  const uint32_t id = pressLiveId();
  uint32_t from = srv->hasArg("ab") ? strtoul(srv->arg("ab").c_str(), nullptr, 10) : 0;
  if (!srv->hasArg("id") || strtoul(srv->arg("id").c_str(), nullptr, 10) != id) from = 0;
  const uint16_t n = pressLiveCount();
  if (from > n) from = 0;
  const RawInfo ri = pressRawInfo();
  jsonf("\"roh\":{\"id\":%lu,\"n\":%lu},", (unsigned long)ri.id, (unsigned long)ri.count);
  jsonf("\"pr\":{\"lauf\":%u,\"id\":%lu,", pressRunning() ? 1u : 0u, (unsigned long)id);
  jsonNumber("s", pressLiveStartMm(), 5);
  jsonNumber("d", pressLivePointMm(), 6);
  jsonf("\"ab\":%lu,\"p\":[", (unsigned long)from);
  const PressPoint *p = pressLivePoints();
  for (uint32_t i = from; i < n; i++) {
    if (p[i].force == POINT_EMPTY) jsonf("%snull", i == from ? "" : ",");
    else jsonf("%s%d", i == from ? "" : ",", (int)p[i].force);
    if ((i & 255) == 255) background();                  // up to 1984 points: empty buffers in between
  }
  jsonf("]},");

  // new log lines (as in /daten)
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
  uint32_t from = srv->hasArg("ab") ? strtoul(srv->arg("ab").c_str(), nullptr, 10) : 0;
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
  jsonf("%s{\"id\":%u,\"name\":\"%s\",\"n\":%lu,\"erst\":\"%s\",\"et\":%lu,\"notiz\":\"", c->first ? "" : ",", m.id,
        m.name, (unsigned long)count, t, (unsigned long)m.created);
  for (const char *q = m.comment; *q; q++) jsonChar(*q);
  jsonf("\"}");
  c->first = false;
}

static void webBatches() {
  uint32_t b, g;
  storageUsage(b, g);
  jsonStart();
  jsonf("{\"aktiv\":%u,\"sp\":{\"b\":%lu,\"g\":%lu},\"liste\":[", batchActive(), (unsigned long)b, (unsigned long)g);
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
  if (!LittleFS.exists(p)) { srv->send(404, "text/plain", "Pressung nicht gefunden"); return; }
  sendFile(p);
}

static void webBatchAction() {
  if (!webWriteAllowed()) return;
  const String a = srv->arg("a");
  const uint16_t id = argId("id");
  bool ok = false;
  if (pressRunning() || drive::busy()) {
    msg.println(F("# Antrieb faehrt - Sitzungen erst im Stillstand aendern."));
  } else if (a == "neu") {
    ok = batchNew(srv->arg("name").c_str(), srv->arg("notiz").c_str()) != 0;
  } else if (a == "wahl") {
    ok = batchSelect(id);
  } else if (a == "zu") {
    batchClose();
    ok = true;
  } else if (a == "aendern") {
    ok = batchEdit(id, srv->arg("name").c_str(), srv->hasArg("notiz") ? srv->arg("notiz").c_str() : nullptr);
  } else if (a == "loeschen") {
    ok = batchDelete(id);
  } else if (a == "presse_loeschen") {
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
  if (!batchReadMeta(id, m, count)) { srv->send(404, "text/plain", "Sitzung nicht gefunden"); return; }
  jsonStart();
  streamExtra(id);
  jsonEnd();
}

static void webWriteExtra() {
  if (!webWriteAllowed()) return;
  if (pressRunning() || drive::busy()) { srv->send(409, "text/plain", "Antrieb faehrt"); return; }
  const String &d = srv->arg("plain");
  if (d.length() > BATCH_EXTRA_MAX) { srv->send(413, "text/plain", "zu gross"); return; }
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
  if (pressRunning() || drive::busy()) { srv->send(409, "text/plain", "Antrieb faehrt"); return; }
  const String &d = srv->arg("plain");
  if (d.length() > STIFF_MAX) { srv->send(413, "text/plain", "zu gross"); return; }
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
  return s == PRESS_OK ? "OK" : s == PRESS_APPROACH_FORCE ? "Kraft im Eilgang" : s == PRESS_DELETED ? "geloescht" : "Abbruch";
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
  if (!batchReadMeta(id, m, count)) { srv->send(404, "text/plain", "Sitzung nicht gefunden"); return; }
  if (pressRunning() || drive::busy()) { srv->send(409, "text/plain", "Antrieb faehrt - Export erst im Stillstand"); return; }

  char ix[40];
  batchPath(ix, sizeof(ix), id, "index.bin");
  char file[80];
  snprintf(file, sizeof(file), "attachment; filename=\"sitzung_%04u.%s\"", id, csv ? "csv" : "json");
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
    jsonf("Sitzung;%u;%s\r\n", m.id, m.name);
    jsonf("Notiz;%s\r\n", m.comment);
    jsonf("Erstellt;%s\r\nExportiert;%s\r\nPressungen;%lu\r\n\r\n", firstPart, now, (unsigned long)batchValidCount(id));
    jsonf("Nr;Zeit;Status;Endgrund;Kontakt [mm];Endpunkt [mm];Presstiefe [mm];Fmax [%s];Weg bei Fmax [mm];", E);
    jsonf("Fend [%s];Fhalt [%s];Fmittel [%s];Sigma [%s];Fmin [%s];Spannweite [%s];", E, E, E, E, E, E);
    jsonf("Arbeit [J];Presszeit [s];Zykluszeit [s];Proben;Verloren;Pressgeschw. [mm/s];Haltezeit [ms];Simulation\r\n");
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
            k.simulated ? "ja" : "");
    }
    if (f) f.close();
    background();
    jsonf("\r\nNr;Weg [mm];Kraft [%s];Zeit [ms]\r\n", E);
    f = LittleFS.open(ix, "r");
    while (f && readHeader(f, k)) { if (k.status != PRESS_DELETED) readPoints(id, k, csvPoint); background(); }
    if (f) f.close();
  } else {
    // jsonf sends at most 255 characters per call: name and note separately
    jsonf("{\"format\":\"waegezelle-sitzung\",\"version\":1,\"sitzung\":{\"id\":%u,\"name\":\"%s\",", m.id, m.name);
    jsonf("\"notiz\":\"%s\",", m.comment);
    jsonf("\"erstellt\":%lu,\"exportiert\":%lu,\"zusatz\":", (unsigned long)m.created, (unsigned long)timeNow());
    streamExtra(id);                                   // load data, sorting, case/v0/CBTO of the press page
    jsonf("},\"pressen\":[");
    File f = LittleFS.open(ix, "r");
    bool first = true;
    while (f && readHeader(f, k)) {
      if (k.status == PRESS_DELETED) continue;
      jsonf("%s{\"nr\":%lu,\"zeit\":%lu,\"status\":\"%s\",\"endgrund\":\"%s\",\"kontakt\":%u,\"simuliert\":%u,",
            first ? "" : ",", (unsigned long)k.nr, (unsigned long)k.timestamp, statusText(k.status),
            drive::stopText((drive::StopReason)k.endReason), k.contact, k.simulated);
      jsonNumber("kontaktMm", k.contactMm, 4); jsonNumber("endMm", k.endMm, 4); jsonNumber("tiefeMm", k.depthMm, 4);
      jsonNumber("fmaxN", k.fmaxN, 2); jsonNumber("fmaxMm", k.fmaxMm, 4); jsonNumber("fendN", k.fendN, 2);
      jsonNumber("fhaltN", k.fholdN, 2); jsonNumber("fmittelN", k.fmeanN, 2); jsonNumber("fsigmaN", k.fsigmaN, 3);
      jsonNumber("fminN", k.fminN, 2); jsonNumber("fspanneN", k.frangeN, 2); jsonNumber("arbeitJ", k.workJ, 4);
      jsonNumber("presszeitS", k.pressTimeS, 3); jsonNumber("zykluszeitS", k.cycleTimeS, 2);
      jsonf("\"proben\":%lu,\"verloren\":%lu,", (unsigned long)k.samples, (unsigned long)k.lost);
      jsonf("\"einstellungen\":{\"tara\":%.1f,\"faktor\":%.6f,\"schritteProMm\":%.3f,\"sps\":%g,\"kalTiefe\":%ld,",
            (double)k.tare, (double)k.factor, (double)k.stepsPerMm, (double)k.sps, (long)k.calDepth);
      jsonf("\"kalEnde\":%ld,\"vPressMmS\":%.3f,\"anfahrtMm\":%.2f,\"haltMs\":%lu},\"punkte\":[",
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
// Batch archive (.wza, layout in archiv.h): lossless backup that can be restored on this or another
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
  if (pressRunning() || drive::busy()) { srv->send(409, "text/plain", "Antrieb faehrt - Export erst im Stillstand"); return; }
  const uint16_t files = batchArchiveFiles(e.id, countArchiveFile, &e);
  if (!files) { srv->send(404, "text/plain", "Sitzung nicht gefunden"); return; }

  char file[80];
  snprintf(file, sizeof(file), "attachment; filename=\"los_%04u.wza\"", e.id);
  srv->sendHeader("Content-Disposition", file);
  srv->sendHeader("Cache-Control", "no-store");
  srv->setContentLength(ARCHIVE_HEADER + (size_t)files * (ARCHIVE_ENTRY + 4) + e.sum);
  srv->send(200, "application/octet-stream", "");
  uint8_t k[ARCHIVE_HEADER];
  archiveWriteHeader(k, e.id, files, e.sum);
  srv->sendContent((const char *)k, sizeof(k));
  batchArchiveFiles(e.id, sendArchiveFile, &e);
  if (e.error) {
    msg.printf("# FEHLER: Archiv von Sitzung %u unvollstaendig (Datei nicht lesbar).\n", e.id);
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
    const bool allowed = srv->method() == HTTP_POST && srv->header("X-Waegezelle") == "1";
    if (allowed && (pressRunning() || drive::busy())) msg.println(F("# Antrieb faehrt - Import erst im Stillstand."));
    importAccepted = allowed && !pressRunning() && !drive::busy() && batchImportStart();
    if (importAccepted) msg.println(F("# Import eines Los-Archivs ..."));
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
  srv->on("/", HTTP_GET, webPressPage);          // main page (seating, evaluation, settings)
  srv->on("/presse", HTTP_GET, webPressPage);    // former address, for bookmarks
  srv->on("/presse/status", HTTP_GET, webPressStatus);
  srv->on("/presse/roh", HTTP_GET, webPressRaw);
  srv->on("/sitzungen", HTTP_GET, webBatches);
  srv->on("/sitzung/index", HTTP_GET, webBatchIndex);
  srv->on("/sitzung/presse", HTTP_GET, webSinglePress);
  srv->on("/sitzung/export", HTTP_GET, webExport);
  srv->on("/sitzung/archiv", HTTP_GET, webArchive);
  srv->on("/sitzung/import", HTTP_POST, webImport, webImportData);
  srv->on("/sitzung/zusatz", HTTP_GET, webReadExtra);
  srv->on("/sitzung/zusatz", HTTP_POST, webWriteExtra);
  srv->on("/sitzung", HTTP_POST, webBatchAction);
  srv->on("/steifigkeit", HTTP_GET, webReadStiffness);
  srv->on("/steifigkeit", HTTP_POST, webWriteStiffness);
  srv->on("/zeit", HTTP_POST, webTime);
}
