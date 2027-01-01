/*
 * mcp_web.cpp - MCP interface (Model Context Protocol) for AI agents (core 0 only)
 *
 *   POST /mcp   JSON-RPC 2.0 according to MCP "Streamable HTTP", stateless: every request stands alone, the
 *               response is always application/json (no SSE, no Mcp-Session-Id). Notifications (without id) -> 202.
 *   GET  /mcp   405 (no event stream from the Pico)
 *
 * Methods: initialize, ping, tools/list, tools/call. Tools (all READ-ONLY):
 *   device_status         readiness, drive, force, active batch, storage, WLAN
 *   device_config         technical parameters: ADC, scale, drive, stroke calibration, press process, simulation,
 *                         datasheet values of the load cell
 *   measurement_diagnosis noise (live, last noise analysis, noise comparison), zero-point history/drift at rest
 *                         (zero_point.h), stiffness from the stroke calibration, lost samples, sensor guard
 *   list_batches          all batches
 *   batch_overview        statistics per press from index.bin (paged) + zusatz.json of the press page
 *   press_curve           force over path of one press, condensed to max_points
 *
 * Result of a tool: a text content that is itself JSON (jsonEscaping() escapes it while sending).
 *
 * Security: there is no tool that changes, moves or saves anything - so /mcp does not need the header
 * X-OpenSmartPress (CSRF protection of the writing routes). Against DNS rebinding (a foreign website whose name is
 * redirected to the IP of the Pico) the MCP specification requires an Origin check: browsers send Origin with
 * every POST; only origins with an IP address, "localhost" or *.local are allowed. Agents outside a browser send
 * no Origin and are always allowed. Like the whole web UI: no password, only meant for your own network.
 *
 * Datasheet values in device_config come from docs/hardware.md - follow up changes there.
 */
#include <WebServer.h>
#include <LittleFS.h>
#include <math.h>
#include "webserver.h"
#include "live_data.h"
#include "wifi_manager.h"
#include "../config.h"
#include "../settings.h"
#include "../adc.h"
#include "../filter.h"
#include "../jobs.h"
#include "../motor.h"
#include "../press.h"
#include "../batches.h"
#include "../processing.h"
#include "../json_reader.h"
#include "../version.h"

static WebServer *srv = nullptr;

static const char *const PROTOCOLS[] = {"2025-11-25", "2025-06-18", "2025-03-26", "2024-11-05"};
static const char PROTOCOL_DEFAULT[] = "2025-06-18";

static constexpr uint16_t BATCH_MAX_DEFAULT   = 100;
static constexpr uint16_t BATCH_MAX_LIMIT     = 500;
static constexpr uint16_t CURVE_DEFAULT     = 400;
// Stiffness from the stroke calibration only from this much travel and force beyond the contact (otherwise just
// measurement uncertainty: 1 step = 1.25 µm at 800 steps/mm, contact threshold ~1 N, cell hysteresis 0.3 % FS = 1.5 N)
static constexpr double   STIFF_PATH_MIN_MM   = 0.05;
static constexpr double   STIFF_FORCE_MIN_N  = 20.0;

// ===========================================================================
// Texts for the agent (UTF-8; escaped while sending)
// ===========================================================================
static const char INSTRUCTIONS[] =
    "Load cell with a press (Raspberry Pi Pico 2 W, ADS1256, 50 kg load cell, stepper motor). Every press (reloading: "
    "seating a bullet in the case) is stored as a force-over-path curve with statistics. "
    "Terms: batch = series of presses, cartridge = press (nr from 1; deleted numbers are missing), "
    "die = tool, neck tension = mean plateau force (fmeanN), break-loose force = insertion peak at the start. "
    "Units: force N, path mm relative to the calibrated tool end point (0, positive = deeper), times Unix seconds "
    "or ms. All tools only read; pressing, moving and settings are only possible in the web UI. "
    "Procedure: device_status, then list_batches, batch_overview (statistics per press, extra = load data, case, "
    "v0/MV, CBTO from the press page) and press_curve for single curves. To judge the measurement chain: "
    "device_config (parameters, datasheet) and measurement_diagnosis (noise, zero drift, stiffness). "
    "While the drive moves, batch_overview and press_curve answer with an error: wait a few seconds "
    "and ask again. According to the datasheet absolute forces are only accurate to about ±0.5 % of the rated load "
    "(±2.5 N), differences between presses are much finer.";

// Tool list (tools/list), must be valid JSON
static const char TOOLS[] = R"J({"tools":[
{"name":"device_status","title":"Device status",
"description":"Snapshot: ready to press (otherwise the reason), state of the drive, position, current force, sensor guard, simulation, setup, stroke calibrated since power-on, active batch, flash storage, WLAN.",
"inputSchema":{"type":"object","properties":{},"additionalProperties":false},
"annotations":{"readOnlyHint":true,"openWorldHint":false}},
{"name":"device_config","title":"Technical configuration",
"description":"All technical parameters: ADC (clock, data rate, PGA, µV/count), scale (tare, calibration factor, sensitivity in mV/V, resolution N/count, smoothing, warning/alarm limit), drive (steps/mm, speeds, contact threshold, maximum force), stroke calibration, press process (approach, press speed, hold time), simulation parameters and the datasheet values of the load cell (non-linearity, hysteresis, creep, temperature coefficients) to put measured values into context.",
"inputSchema":{"type":"object","properties":{},"additionalProperties":false},
"annotations":{"readOnlyHint":true,"openWorldHint":false}},
{"name":"measurement_diagnosis","title":"Diagnosis of the measurement chain",
"description":"Figures to judge the measurement chain. noise_live: statistics of the last seconds at full data rate (only meaningful if drive_quiet_now is true and the cell is unloaded). noise_analysis / noise_comparison: result of the last noise analysis or of the comparison of several data rates (since power-on, otherwise null). zero_point: reading at rest between presses, one entry per 2 min over up to 8 h (mean, spread, evaluated rest time) with linear drift in N/h - shows temperature drift and creep after load (shift of the weight). stiffness of frame + tool without a cartridge (N/mm, compliance µm/N; determined false with a reason as long as there is no measurement): preferred source is the stored stiffness check (check: line from 20 % of the peak force, R², linearity and hysteresis in % of the peak force, zero return, calibration factor then and now, with history also all points), otherwise the stroke calibration if it goes at least 0.05 mm and 20 N beyond the contact. data_flow: lost samples, ring buffer, sensor guard.",
"inputSchema":{"type":"object","properties":{"history":{"type":"boolean","description":"Also send the zero-point history (up to 240 entries) and the points of the stiffness check. Default true."}},"additionalProperties":false},
"annotations":{"readOnlyHint":true,"openWorldHint":false}},
{"name":"list_batches","title":"List batches",
"description":"All batches with id, name, note, number of valid presses and creation time, plus the active batch and the storage usage.",
"inputSchema":{"type":"object","properties":{},"additionalProperties":false},
"annotations":{"readOnlyHint":true,"openWorldHint":false}},
{"name":"batch_overview","title":"Statistics of a batch",
"description":"Statistics per press of a batch, in pages (from, max; next_nr for the next page, null = end). Fields per press: nr, time_unix, status (OK / aborted / force during approach / not seated = no die stop detected although seating to the die stop is on), end_reason, contact, simulated, contactMm, endMm, depthMm (press depth), fmaxN and fmaxMm (highest force and the path there), fendN (force at the end point), fholdN (after the hold time), fmeanN / fsigmaN / fminN / frangeN (from contact to end point; fmeanN = neck tension), workJ, pressTimeS, cycleTimeS, samples, lost, points, tare, factor, sps, vPressMmS, approachMm, holdMs. extra = data of the press page, stored with German keys: lad (load data: kaliber cartridge, geschoss bullet, huelse case, pulver powder, ladung charge, zuender primer, ...), sort (sorting: kw metric, modus mode, soll target, a/b limits), nh (next case), ve (velocity unit), p = per press number {h case, v v0/MV, c CBTO, f flyer, b remark}, stand (range data).",
"inputSchema":{"type":"object","properties":{"batch":{"type":"integer","minimum":1,"description":"batch id from list_batches; missing = active batch"},"from":{"type":"integer","minimum":1,"description":"first press number, default 1"},"max":{"type":"integer","minimum":1,"maximum":500,"description":"at most this many presses, default 100"},"extra":{"type":"boolean","description":"also send the extra data of the press page, default true"}},"additionalProperties":false},
"annotations":{"readOnlyHint":true,"openWorldHint":false}},
{"name":"press_curve","title":"Force-path curve of a press",
"description":"Curve of a press: statistics (as in batch_overview) and points [path_mm, force_N, t_ms] (t from the start of pressing). Up to 1984 path segments are stored; every group of consecutive ones is averaged so that at most max_points result. Exact highest force: fmaxN in the statistics.",
"inputSchema":{"type":"object","properties":{"batch":{"type":"integer","minimum":1,"description":"batch id; missing = active batch"},"nr":{"type":"integer","minimum":1,"description":"press number"},"max_points":{"type":"integer","minimum":10,"maximum":1984,"description":"at most this many points, default 400"}},"required":["nr"],"additionalProperties":false},
"annotations":{"readOnlyHint":true,"openWorldHint":false}}
]})J";

// ===========================================================================
// Helpers
// ===========================================================================
static char idText[68] = "null";            // id of the current request (raw text: number or text in "")

static void background() { webBackground(); }

static const char *yesNo(bool b) { return b ? "true" : "false"; }

// Number as a JSON field (NaN/infinite -> null)
static void number(const char *name, double v, uint8_t decimals, bool comma = true) {
  if (isfinite(v)) jsonf("\"%s\":%.*f%s", name, decimals, v, comma ? "," : "");
  else             jsonf("\"%s\":null%s", name, comma ? "," : "");
}

// Content of a JSON string: ASCII escaped, valid UTF-8 kept, broken sequences (truncated names) dropped
static void textContent(const char *t) {
  while (*t) {
    const uint8_t c = (uint8_t)*t;
    if (c < 0x80) { jsonChar(*t++); continue; }
    const int k = (c >= 0xF0 && c < 0xF8) ? 3 : (c >= 0xE0) && (c < 0xF0) ? 2 : (c >= 0xC2 && c < 0xE0) ? 1 : -1;
    bool ok = k > 0;
    for (int j = 1; ok && j <= k; j++) ok = ((uint8_t)t[j] & 0xC0) == 0x80;
    if (ok) { jsonText(t, (size_t)k + 1); t += k + 1; }
    else t++;
  }
}

static void textField(const char *name, const char *t, bool comma = true) {
  jsonf("\"%s\":\"", name);
  textContent(t);
  jsonf("\"%s", comma ? "," : "");
}

// N per count (NaN without a factor)
static double newtonsPerCount() {
  const double absFactor = fabs((double)cfg.factor);
  return absFactor > 0.0 ? N_PER_GRAM / absFactor : NAN;
}

static const char *sensorText(uint8_t s) {
  return s == 0 ? "ok" : s == 1 ? "clipped" : "frozen";
}

static const char *statusText(uint8_t s) {
  return s == PRESS_OK ? "OK" : s == PRESS_APPROACH_FORCE ? "force during approach" : s == PRESS_DELETED ? "deleted" : s == PRESS_NOT_SEATED ? "not seated"
                                                                                                  : "aborted";
}

static bool driveMoving() { return pressRunning() || drive::busy(); }

// ----- Responses -----
static void sendError(int code, const char *text, int http = 200) {
  char buf[200];
  snprintf(buf, sizeof(buf), "{\"jsonrpc\":\"2.0\",\"id\":%s,\"error\":{\"code\":%d,\"message\":\"%s\"}}", idText, code,
           text);
  srv->sendHeader("Cache-Control", "no-store");
  srv->send(http, "application/json", buf);
}

static void resultStart() {
  jsonStart("application/json");
  jsonf("{\"jsonrpc\":\"2.0\",\"id\":%s,\"result\":", idText);
}

static void resultEnd() {
  jsonEscaping(false);
  jsonf("}");
  jsonEnd();
}

// Result of a tool: a text content with the JSON in between
static void toolStart() {
  resultStart();
  jsonf("{\"content\":[{\"type\":\"text\",\"text\":\"");
  jsonEscaping(true);
}

static void toolEnd() {
  jsonEscaping(false);
  jsonf("\"}],\"isError\":false}");
  resultEnd();
}

// Execution error (MCP: as a result with isError, so that the agent sees the text); text ASCII without "
static void toolError(const char *text) {
  resultStart();
  jsonf("{\"content\":[{\"type\":\"text\",\"text\":\"%s\"}],\"isError\":true}", text);
  resultEnd();
}

// ----- Arguments -----
static JsonSpan arguments;               // params.arguments (empty if there are none)

// Integer argument; missing -> defaultVal. false: present, but not a number or outside [min, max]
static bool argNumber(const char *name, long defaultVal, long min, long max, long &value) {
  JsonSpan v;
  value = defaultVal;
  if (!jsonread::field(arguments, name, v) || jsonread::kind(v) == 'n') return true;   // missing or null
  double d;
  if (!jsonread::asNumber(v, d) || d != floor(d) || d < (double)min || d > (double)max) return false;
  value = (long)d;
  return true;
}

static bool argBool(const char *name, bool defaultVal, bool &value) {
  JsonSpan v;
  value = defaultVal;
  if (!jsonread::field(arguments, name, v) || jsonread::kind(v) == 'n') return true;
  return jsonread::asBool(v, value);
}

// Batch from the argument "batch" or the active one; 0 = error already sent
static uint16_t argBatch(BatchMeta &m, uint32_t &count) {
  long batch;
  if (!argNumber("batch", 0, 1, 65535, batch)) { toolError("Argument batch invalid"); return 0; }
  if (batch == 0) batch = batchActive();
  if (batch == 0) { toolError("No batch given and none active - give a batch id from list_batches"); return 0; }
  if (!batchReadMeta((uint16_t)batch, m, count)) { toolError("Batch not found"); return 0; }
  return (uint16_t)batch;
}

// ===========================================================================
// Tools
// ===========================================================================
static void toolStatus() {
  const drive::Status s = drive::status();
  char reason[80] = "";
  const bool ready = pressReady(reason, sizeof(reason));
  const double spmm = mot.stepsPerMm > 0.0f ? mot.stepsPerMm : NAN;

  toolStart();
  jsonf("{\"time_unix\":%lu,\"uptime_s\":%lu,\"firmware\":\"%s\",\"firmware_date\":\"%s\",\"ready\":%s,",
        (unsigned long)timeNow(), (unsigned long)(millis() / 1000), FW_VERSION, fwDate(), yesNo(ready));
  textField("reason", reason);
  jsonf("\"drive\":{\"state\":\"%s\",\"busy\":%s,\"alarm\":%s,\"referenced\":%s,\"last_stop\":\"%s\",",
        drive::stateText(s.state), yesNo(drive::busy()), yesNo(s.alarm), yesNo(s.referenced),
        drive::stopText(s.lastStop));
  number("position_mm", s.position / spmm, 3, false);
  jsonf("},");
  number("force_N", adsOk ? toGrams(filterMean()) * N_PER_GRAM : NAN, 2);
  jsonf("\"sensor\":\"%s\",\"adc_ok\":%s,\"simulation\":%s,\"job_running\":%s,\"press_running\":%s,",
        sensorText(s.sensor), yesNo(adsOk), yesNo(motorSimulation()), yesNo(jobRunning()), yesNo(pressRunning()));
  jsonf("\"stroke_calibrated_since_power_on\":%s,\"setup\":{\"drive_checked\":%s,\"done\":%s},",
        yesNo(motorEndpointCurrent()), yesNo(cfg.setupFlags & SETUP_DRIVE_CHECKED),
        yesNo(cfg.setupFlags & SETUP_DONE));
  if (batchActive()) {
    const BatchMeta &m = batchActiveMeta();
    jsonf("\"active_batch\":{\"id\":%u,", m.id);
    textField("name", m.name);
    jsonf("\"presses\":%lu},", (unsigned long)batchValidCount(m.id));
  } else {
    jsonf("\"active_batch\":null,");
  }
  uint32_t b, g;
  storageUsage(b, g);
  jsonf("\"storage\":{\"used_bytes\":%lu,\"total_bytes\":%lu},", (unsigned long)b, (unsigned long)g);
  const WifiState ws = wifiStatus();
  jsonf("\"wifi\":{\"name\":\"%s\",\"ip\":\"%s\",\"rssi_dbm\":%ld,\"hotspot\":%s}}", ws.name ? ws.name : "",
        ws.ip.toString().c_str(), ws.rssi, yesNo(ws.hotspot));
  toolEnd();
}

static void toolConfiguration() {
  const double spmm = mot.stepsPerMm > 0.0f ? mot.stepsPerMm : NAN;
  const double uv = ads.microvoltsPerCount();
  const double absFactor = fabs((double)cfg.factor);
  const double N = N_PER_GRAM;

  toolStart();
  jsonf("{\"adc\":{\"clock_hz\":%.0f,\"rate_name_sps\":%g,\"rate_sps\":%g,\"pga\":%u,\"uv_per_count\":%.6g,", (double)ADS_CLOCK_HZ,
        (double)ads.rateName(), (double)ads.sampleRate(), ads.gain(), uv);
  jsonf("\"vref_v\":%.3f,\"excitation_v\":%.2f,\"continuous\":%s},", (double)VREF_V, (double)EXCITATION_V,
        yesNo(ads.isContinuous()));

  jsonf("\"scale\":{\"rated_load_N\":%.1f,\"tare_counts\":%.1f,\"factor_counts_per_g\":%.5f,\"calibrated\":%s,",
        RATED_LOAD_G * N, cfg.tare, (double)cfg.factor, yesNo(cfg.calibrated));
  number("sensitivity_mv_v", absFactor * RATED_LOAD_G * uv / 1000.0 / EXCITATION_V, 4);
  number("resolution_N_per_count", newtonsPerCount(), 7);
  jsonf("\"smoothing_ms\":%u,\"smoothing_actual_s\":%.4f,\"warning_limit_N\":%.1f,\"alarm_limit_N\":%.1f},",
        cfg.filterMs, cfg.filterMs ? filterSeconds() : 0.0, WARN_LIMIT_G * N, ALARM_LIMIT_G * N);

  jsonf("\"drive\":{\"steps_per_mm\":%.4f,\"v_search_mm_s\":%.3f,\"v_jog_mm_s\":%.3f,\"accel_mm_s2\":%.1f,",
        (double)mot.stepsPerMm, (double)mot.vSearchMmS, (double)mot.vJogMmS, (double)mot.accMmS2);
  jsonf("\"stroke_mm\":%.2f,\"contact_N\":%.3f,\"max_force_set_N\":%.1f,\"max_force_effective_N\":%.1f,",
        (double)mot.strokeMm, mot.contactG * N, mot.maxForceG * N, motorMaxForceG() * N);
  jsonf("\"overtravel_steps\":%ld,\"dir_down\":%u,\"inverted\":%u,\"ena_mode\":%u,\"alm_mode\":%u,\"cal_return_mm\":%.2f,",
        (long)mot.overSteps, mot.dirDown, mot.inverted, mot.enaMode, mot.almMode, mot.calReturn100 * 0.01);
  number("compliance_compensation_um_per_N", motorCompliance(), 3);
  jsonf("\"seat_to_die_stop\":%s,", yesNo(motorDieStopMode()));
  number("press_on_force_N", pres.stopForceG * N, 1, false);
  jsonf("},");

  jsonf("\"stroke_calibration\":{\"valid\":%s,\"since_power_on\":%s,\"ended_by\":\"%s\",", yesNo(mot.calValid),
        yesNo(motorEndpointCurrent()), mot.calReason == 2 ? "maximum force" : mot.calReason == 1 ? "overtravel" : "-");
  number("contact_below_start_mm", mot.calValid ? mot.calDepth / spmm : NAN, 3);
  number("end_point_after_contact_mm", mot.calValid ? mot.calEnd / spmm : NAN, 4);
  number("end_point_force_N", mot.calValid ? mot.calForceG * N : NAN, 1, false);
  jsonf("},");

  jsonf("\"press\":{\"approach_mm\":%.2f,\"v_press_mm_s\":%.3f,\"hold_ms\":%lu,\"v_approach_mm_s\":%.2f,\"v_return_mm_s\":%.2f,",
        (double)pres.approachMm, (double)pres.vPressMmS, (unsigned long)pres.holdMs, (double)pres.vApproachMmS,
        (double)pres.vReturnMmS);
  jsonf("\"press_path_max_mm\":%.1f,\"curve_points_max\":%u,\"curve_force_resolution_N\":%.3f},", (double)PRESS_PATH_MAX_MM,
        PRESS_POINTS_MAX, (double)FORCE_N_PER_STEP);

  const SimSettings &se = motorSimSettings();
  jsonf("\"simulation\":{\"active\":%s,\"tool_mm\":%.2f,\"path_mm\":%.2f,\"fmin_N\":%.1f,\"fmax_N\":%.1f,",
        yesNo(motorSimulation()), (double)se.toolMm, (double)se.pathMm, se.fminG * N, se.fmaxG * N);
  jsonf("\"noise_N\":%.2f,\"crack_percent\":%.1f,\"peak_percent\":%.1f},", se.noiseG * N,
        (double)se.crackPercent, (double)se.peakPercent);

  // docs/hardware.md, section on the load cell
  jsonf("\"load_cell_datasheet\":{\"rated_load_kg\":50,\"sensitivity_mv_v\":\"1.0-2.0\",\"nonlinearity_percent_fs\":0.5,"
        "\"hysteresis_percent_fs\":0.3,\"repeatability_percent_fs\":0.3,");
  jsonf("\"creep_30min_percent_fs\":0.1,\"tc_zero_percent_fs_per_10K\":0.1,\"tc_span_percent_fs_per_10K\":0.1,"
        "\"safe_overload_percent_fs\":120,\"ultimate_load_percent_fs\":150}}");
  toolEnd();
}

// Fields of a noise measurement (without brackets, without a trailing comma)
static void noiseFields(const NoiseResult &e, double nc) {
  jsonf("\"sps\":%g,\"rate_actual_sps\":%.2f,\"n\":%lu,\"lost\":%lu,\"clipped\":%s,", (double)e.sps, e.rateActual,
        (unsigned long)e.n, (unsigned long)e.lost, yesNo(e.clip));
  number("sigma_counts", e.sigma, 3);
  number("sigma_N", e.sigma * nc, 5);
  number("sigma_10sps_N", e.sigma10 > 0.0 ? e.sigma10 * nc : NAN, 5);
  number("peak_to_peak_N", (double)(e.maximum - e.minimum) * nc, 4);
  number("enob_bit", e.sigma > 0.0 ? log2(16777216.0 / e.sigma) : NAN, 2);
  number("noise_free_bit", e.sigma > 0.0 ? log2(16777216.0 / (6.6 * e.sigma)) : NAN, 2, false);
}

// Stiffness (field "stiffness", followed by a comma). Source 1: the stored stiffness check of the page
// Scale & drive (/steif.json, layout in the README). Source 2: the stroke calibration, but only with enough travel
// and force beyond the contact - it usually goes only a few steps further (mp over), and then the secant
// contact threshold -> endpoint is pure measurement uncertainty and is not reported as stiffness.
static void sendStiffness(bool checkPoints) {
  // --- Check from /steif.json (written by the browser, so verify everything read individually) ---
  char *text = nullptr;
  size_t textN = 0;
  {
    File f = LittleFS.open(STIFF_FILE, "r");
    if (f && f.size() >= 2 && f.size() <= STIFF_MAX) {
      text = (char *)malloc(f.size());
      if (text) textN = f.read((uint8_t *)text, f.size());
    }
    if (f) f.close();
  }
  const JsonSpan root{text, textN};
  JsonSpan result{}, stored{}, v;
  // Field names of version 2; files of older firmware (version 1) have German names
  auto field = [](const JsonSpan &obj, const char *name, const char *nameV1, JsonSpan &out) {
    return jsonread::field(obj, name, out) || jsonread::field(obj, nameV1, out);
  };
  const bool hasCheck = text && field(root, "result", "erg", result) && jsonread::kind(result) == '{';
  if (hasCheck) field(root, "settings", "einst", stored);
  auto value = [&field](const JsonSpan &obj, const char *name, const char *nameV1 = "") {
    JsonSpan w;
    double d;
    return (field(obj, name, nameV1, w) && jsonread::asNumber(w, d) && isfinite(d)) ? d : NAN;
  };
  const double kGmm = hasCheck ? value(result, "k_g_mm") : NAN;          // g per mm
  const bool checkOk = isfinite(kGmm) && kGmm > 0.0;
  const double checkNmm = checkOk ? kGmm * N_PER_GRAM : NAN;

  // --- Stroke calibration ---
  const double spmm = mot.stepsPerMm > 0.0f ? mot.stepsPerMm : NAN;
  const bool calPresent = mot.calValid && mot.calEnd > 0 && isfinite(spmm);
  const double pathMm = calPresent ? mot.calEnd / spmm : NAN;
  const double forceN = calPresent ? mot.calForceG * N_PER_GRAM : NAN;
  const double thresholdN = mot.contactG * N_PER_GRAM;
  const char *calReason = "";
  if (!calPresent)                                                       calReason = "no stroke calibration stored";
  else if (pathMm < STIFF_PATH_MIN_MM)                                calReason = "moves too little beyond the contact (increase mp over)";
  else if (forceN < STIFF_FORCE_MIN_N || forceN < 10.0 * thresholdN) calReason = "force at the end point too small";
  const bool calOk = calReason[0] == '\0';
  const double calNmm = calOk ? forceN / pathMm : NAN;

  const double nmm = checkOk ? checkNmm : calNmm;
  jsonf("\"stiffness\":{\"determined\":%s,\"source\":%s,\"reason\":\"%s\",", yesNo(checkOk || calOk),
        checkOk ? "\"stiffness check\"" : calOk ? "\"stroke calibration\"" : "null",
        (checkOk || calOk) ? "" : "Not determined yet: run the stiffness check on the page Scale & drive");
  number("stiffness_N_per_mm", nmm, 1);
  number("compliance_um_per_N", 1000.0 / nmm, 4);

  // Check: statistics in N, points unchanged (g)
  if (hasCheck) {
    jsonf("\"check\":{\"valid\":%s,", yesNo(checkOk));
    const double timestamp = value(root, "time", "zeit");
    if (isfinite(timestamp) && timestamp > 0) jsonf("\"time_unix\":%.0f,", timestamp);
    else                            jsonf("\"time_unix\":null,");
    number("target_force_N", value(stored, "target_g", "ziel_g") * N_PER_GRAM, 1);
    number("peak_force_N", value(result, "peak_g", "spitze_g") * N_PER_GRAM, 2);
    number("path_at_peak_mm", value(result, "x_peak_mm", "x_spitze_mm"), 4);
    number("stiffness_N_per_mm", checkNmm, 1);
    number("compliance_um_per_N", 1000.0 / checkNmm, 4);
    number("r2", value(result, "r2"), 6);
    number("linearity_percent", value(result, "lin_percent", "lin_prozent"), 3);
    number("hysteresis_percent", value(result, "hyst_percent", "hyst_prozent"), 3);
    number("zero_return_N", value(result, "zero_g", "null_g") * N_PER_GRAM, 4);
    number("line_zero_mm", value(result, "x0_mm"), 4);
    number("line_points", value(result, "n"), 0);
    number("line_from_mm", value(result, "xa_mm"), 4);
    number("line_to_mm", value(result, "xb_mm"), 4);
    number("factor_at_check", value(stored, "factor", "faktor"), 5);
    number("factor_now", cfg.factor, 5, false);
    if (checkPoints && field(root, "points", "punkte", v) && jsonread::kind(v) == '[') {
      jsonf(",\"points_note\":\"phase zero/loading/unloading (older files: null/belasten/entlasten), path from the tool end point, force and spread in g\","
            "\"points_columns\":[\"phase\",\"path_mm\",\"force_g\",\"spread_g\"],\"points\":");
      jsonText(v.p, v.n);
    }
    jsonf("},");
  } else {
    jsonf("\"check\":null,");
  }
  free(text);

  jsonf("\"stroke_calibration\":{\"meaningful\":%s,\"reason\":\"%s\",\"since_power_on\":%s,", yesNo(calOk), calReason,
        yesNo(motorEndpointCurrent()));
  jsonf("\"minimum\":{\"path_mm\":%.2f,\"force_N\":%.0f},", STIFF_PATH_MIN_MM, STIFF_FORCE_MIN_N);
  number("contact_threshold_N", thresholdN, 3);
  number("path_mm", pathMm, 4);
  number("force_N", forceN, 1);
  number("stiffness_N_per_mm", calNmm, 1, false);
  jsonf("}},");
}

static void toolDiagnosis() {
  bool history;
  if (!argBool("history", true, history)) { toolError("Argument history must be true or false"); return; }
  const double nc = newtonsPerCount();
  const drive::Status s = drive::status();
  const bool quiet = !driveMoving() && !jobRunning();
  const uint32_t now = millis();

  toolStart();
  jsonf("{\"drive_quiet_now\":%s,", yesNo(quiet));

  // --- Live statistics (live_data.cpp) ---
  if (webResultId > 0) {
    const NoiseResult &e = webResult;
    jsonf("\"noise_live\":{\"window_s\":%.2f,", (double)webStatSec);
    noiseFields(e, nc);
    jsonf(",");
    number("sigma_smoothed_N", webResultSmooth > 0.0 ? webResultSmooth * nc : NAN, 5);
    number("mean_above_tare_N", (e.mean - cfg.tare) * nc, 3, false);
    jsonf("},");
  } else {
    jsonf("\"noise_live\":null,");
  }

  // --- last noise analysis / last noise comparison ---
  NoiseResult r;
  uint32_t tz;
  if (lastNoiseAnalysis(r, tz)) {
    jsonf("\"noise_analysis\":{\"age_s\":%lu,", (unsigned long)((now - tz) / 1000));
    noiseFields(r, nc);
    jsonf("},");
  } else {
    jsonf("\"noise_analysis\":null,");
  }
  const NoiseResult *rv;
  const uint8_t nv = lastNoiseCompare(rv, tz);
  if (nv > 0) {
    jsonf("\"noise_comparison\":{\"age_s\":%lu,\"rates\":[", (unsigned long)((now - tz) / 1000));
    for (uint8_t i = 0; i < nv; i++) {
      jsonf("%s{", i ? "," : "");
      noiseFields(rv[i], nc);
      jsonf("}");
    }
    jsonf("]},");
  } else {
    jsonf("\"noise_comparison\":null,");
  }

  // --- Zero point at rest (zero_point.h) ---
  const ZeroHistory &np = zeroHistory();
  const uint16_t n = np.count();
  double sx = 0, sy = 0, sxx = 0, sxy = 0, ymin = INFINITY, ymax = -INFINITY;
  for (uint16_t i = 0; i < n; i++) {
    const ZeroEntry &e = np.entry(i);
    const double x = -(double)(now - e.tMs) / 3600000.0;              // h, negative = before now
    const double y = ((double)e.mean - cfg.tare) * nc;
    sx += x; sy += y; sxx += x * x; sxy += x * y;
    if (y < ymin) ymin = y;
    if (y > ymax) ymax = y;
  }
  const double denominator = n * sxx - sx * sx;
  jsonf("\"zero_point\":{\"tare_counts\":%.1f,\"interval_s\":%lu,\"entries\":%u,", cfg.tare,
        (unsigned long)(ZeroHistory::SECTION_MS / 1000), n);
  number("current_N", adsOk && quiet ? (filterMean() - cfg.tare) * nc : NAN, 3);
  number("drift_N_per_h", n >= 3 && denominator > 0.0 ? (n * sxy - sx * sy) / denominator : NAN, 4);
  number("range_N", n > 0 ? ymax - ymin : NAN, 4, false);
  if (history) {
    jsonf(",\"history_columns\":[\"age_s\",\"mean_N\",\"sigma_N\",\"rest_s\"],\"history\":[");
    for (uint16_t i = 0; i < n; i++) {
      const ZeroEntry &e = np.entry(i);
      jsonf("%s[%lu,%.4f,%.5f,%.1f]", i ? "," : "", (unsigned long)((now - e.tMs) / 1000),
            ((double)e.mean - cfg.tare) * nc, e.sigma100 * 0.01 * nc, e.quietDs * 0.1);
      if ((i & 63) == 63) background();
    }
    jsonf("]");
  }
  jsonf("},");

  sendStiffness(history);

  // --- Data flow ---
  jsonf("\"data_flow\":{\"lost_samples_total\":%lu,\"ring_buffer_max\":%lu,\"ring_buffer_size\":%lu,"
        "\"sensor\":\"%s\"}}",
        (unsigned long)ads.overruns(), (unsigned long)ads.ringMaximum(), (unsigned long)ADS1256::RING_SIZE,
        sensorText(s.sensor));
  toolEnd();
}

static bool listFirst = true;

static void batchEntry(const BatchMeta &m, uint32_t count, void *) {
  jsonf("%s{\"id\":%u,", listFirst ? "" : ",", m.id);
  textField("name", m.name);
  textField("note", m.comment);
  jsonf("\"presses\":%lu,\"created_unix\":%lu,\"active\":%s}", (unsigned long)count, (unsigned long)m.created,
        yesNo(m.id == batchActive()));
  listFirst = false;
}

static void toolBatches() {
  uint32_t b, g;
  storageUsage(b, g);
  toolStart();
  jsonf("{\"active\":%u,\"storage\":{\"used_bytes\":%lu,\"total_bytes\":%lu},\"batches\":[", batchActive(),
        (unsigned long)b, (unsigned long)g);
  listFirst = true;
  listBatches(batchEntry, nullptr);
  jsonf("]}");
  toolEnd();
}

// Statistics of a press as a JSON object (keys as in the JSON export /batch/export, settings flat)
static void pressObject(const PressHeader &k) {
  jsonf("{\"nr\":%lu,\"time_unix\":%lu,\"status\":\"%s\",\"end_reason\":\"%s\",\"contact\":%u,\"simulated\":%u,",
        (unsigned long)k.nr, (unsigned long)k.timestamp, statusText(k.status), drive::stopText((drive::StopReason)k.endReason),
        k.contact, k.simulated);
  number("contactMm", k.contactMm, 4); number("endMm", k.endMm, 4); number("depthMm", k.depthMm, 4);
  number("fmaxN", k.fmaxN, 2); number("fmaxMm", k.fmaxMm, 4); number("fendN", k.fendN, 2); number("fholdN", k.fholdN, 2);
  number("fmeanN", k.fmeanN, 2); number("fsigmaN", k.fsigmaN, 3); number("fminN", k.fminN, 2);
  number("frangeN", k.frangeN, 2); number("workJ", k.workJ, 4); number("pressTimeS", k.pressTimeS, 3);
  number("cycleTimeS", k.cycleTimeS, 2);
  jsonf("\"samples\":%lu,\"lost\":%lu,\"points\":%u,\"tare\":%.1f,\"factor\":%.5f,\"sps\":%g,",
        (unsigned long)k.samples, (unsigned long)k.lost, k.points, (double)k.tare, (double)k.factor, (double)k.sps);
  jsonf("\"vPressMmS\":%.3f,\"approachMm\":%.2f,\"holdMs\":%lu}", (double)k.vPressMmS, (double)k.approachMm,
        (unsigned long)k.holdMs);
}

// zusatz.json unchanged (escaped while sending), "{}" without a file
static void sendExtra(uint16_t id) {
  char p[40];
  batchPath(p, sizeof(p), id, "zusatz.json");
  File f = LittleFS.open(p, "r");
  if (!f || f.size() < 2) { if (f) f.close(); jsonf("{}"); return; }
  char buf[256];
  for (;;) {
    const int n = f.read((uint8_t *)buf, sizeof(buf));
    if (n <= 0) break;
    jsonText(buf, (size_t)n);
    background();
  }
  f.close();
}

static void toolBatch() {
  BatchMeta m;
  uint32_t count;
  const uint16_t id = argBatch(m, count);
  if (!id) return;
  long from, max;
  bool extraData;
  if (!argNumber("from", 1, 1, 0x7FFFFFFFL, from)) { toolError("Argument from invalid (from 1)"); return; }
  if (!argNumber("max", BATCH_MAX_DEFAULT, 1, BATCH_MAX_LIMIT, max)) { toolError("Argument max invalid (1..500)"); return; }
  if (!argBool("extra", true, extraData)) { toolError("Argument extra must be true or false"); return; }
  if (driveMoving()) { toolError("Drive moving - try again after the press"); return; }

  toolStart();
  jsonf("{\"batch\":{\"id\":%u,", m.id);
  textField("name", m.name);
  textField("note", m.comment);
  jsonf("\"created_unix\":%lu,\"active\":%s},\"valid_presses\":%lu,\"numbers_assigned\":%lu,",
        (unsigned long)m.created, yesNo(id == batchActive()), (unsigned long)batchValidCount(id),
        (unsigned long)count);
  if (extraData) {
    jsonf("\"extra\":");
    sendExtra(id);
    jsonf(",");
  }
  jsonf("\"from\":%ld,\"presses\":[", from);

  char ix[40];
  batchPath(ix, sizeof(ix), id, "index.bin");
  File f = LittleFS.open(ix, "r");
  uint32_t nextNr = 0;
  if (f && (uint32_t)from <= count && f.seek((uint32_t)(from - 1) * sizeof(PressHeader))) {
    PressHeader k;
    long sent = 0;
    while (f.read((uint8_t *)&k, sizeof(k)) == sizeof(k) && k.magic == PRESS_MAGIC) {
      if (k.status == PRESS_DELETED) continue;
      if (sent == max) { nextNr = k.nr; break; }
      if (sent) jsonf(",");
      pressObject(k);
      if ((++sent & 15) == 0) background();
    }
  }
  if (f) f.close();
  if (nextNr) jsonf("],\"next_nr\":%lu}", (unsigned long)nextNr);
  else          jsonf("],\"next_nr\":null}");
  toolEnd();
}

static void toolCurve() {
  BatchMeta m;
  uint32_t count;
  const uint16_t id = argBatch(m, count);
  if (!id) return;
  long nr, maxp;
  if (!argNumber("nr", 0, 1, 0x7FFFFFFFL, nr) || nr == 0) { toolError("Argument nr missing or invalid (from 1)"); return; }
  if (!argNumber("max_points", CURVE_DEFAULT, 10, PRESS_POINTS_MAX, maxp)) {
    toolError("Argument max_points invalid (10..1984)");
    return;
  }
  if (driveMoving()) { toolError("Drive moving - try again after the press"); return; }
  char pf[40];
  pressPath(pf, sizeof(pf), id, (uint32_t)nr);
  File f = LittleFS.open(pf, "r");
  PressHeader k;
  if (!f || f.read((uint8_t *)&k, sizeof(k)) != sizeof(k) || k.magic != PRESS_MAGIC) {
    if (f) f.close();
    toolError("Press not found (number too large or deleted)");
    return;
  }
  uint16_t group = (uint16_t)((k.points + maxp - 1) / maxp);   // this many stored points are combined into one
  if (group == 0) group = 1;

  toolStart();
  jsonf("{\"batch\":%u,\"press\":", id);
  pressObject(k);
  jsonf(",\"group\":%u,\"point_mm\":%.5f,\"columns\":[\"path_mm\",\"force_N\",\"t_ms\"],\"curve\":[", group,
        (double)k.pointMm * group);
  PressPoint buf[64];
  uint16_t i = 0, inGroup = 0, valid = 0;
  double sumPath = 0.0, sumForce = 0.0;
  uint16_t tLast = 0;
  bool first = true;
  while (i < k.points) {
    const uint16_t mm = (uint16_t)min<uint32_t>(64u, (uint32_t)(k.points - i));
    if ((size_t)f.read((uint8_t *)buf, mm * sizeof(PressPoint)) != mm * sizeof(PressPoint)) break;
    for (uint16_t j = 0; j < mm; j++, i++) {
      const PressPoint &p = buf[j];
      if (p.force != POINT_EMPTY) {
        sumPath += k.startMm + i * k.pointMm;
        sumForce += p.force * FORCE_N_PER_STEP;
        tLast = p.tMs;
        valid++;
      }
      if (++inGroup == group || i + 1 == k.points) {
        if (valid) {
          jsonf("%s[%.4f,%.2f,%u]", first ? "" : ",", sumPath / valid, sumForce / valid, tLast);
          first = false;
        }
        inGroup = valid = 0;
        sumPath = sumForce = 0.0;
      }
    }
    background();
  }
  f.close();
  jsonf("]}");
  toolEnd();
}

struct Tool {
  const char *name;
  void (*fn)();
};
static const Tool TOOL_LIST[] = {
    {"device_status", toolStatus}, {"device_config", toolConfiguration}, {"measurement_diagnosis", toolDiagnosis},
    {"list_batches", toolBatches}, {"batch_overview", toolBatch},        {"press_curve", toolCurve},
};

// ===========================================================================
// JSON-RPC
// ===========================================================================
static void initialize(const JsonSpan &request) {
  static const char *const PATH[] = {"params", "protocolVersion"};
  JsonSpan v;
  char requested[16] = "";
  if (jsonread::path(request, PATH, 2, v)) jsonread::asText(v, requested, sizeof(requested));
  const char *version = PROTOCOL_DEFAULT;
  for (const char *p : PROTOCOLS)
    if (strcmp(requested, p) == 0) version = p;

  resultStart();
  jsonf("{\"protocolVersion\":\"%s\",\"capabilities\":{\"tools\":{\"listChanged\":false}},", version);
  jsonf("\"serverInfo\":{\"name\":\"opensmartpress\",\"title\":\"OpenSmartPress\",\"version\":\"%s\"},\"instructions\":\"",
        FW_VERSION);
  jsonEscaping(true);
  jsonText(INSTRUCTIONS, sizeof(INSTRUCTIONS) - 1);
  jsonEscaping(false);
  jsonf("\"}");
  resultEnd();
}

static void callTool(const JsonSpan &request) {
  static const char *const PATH_NAME[] = {"params", "name"};
  static const char *const PATH_ARG[] = {"params", "arguments"};
  JsonSpan v;
  char name[32];
  if (!jsonread::path(request, PATH_NAME, 2, v) || !jsonread::asText(v, name, sizeof(name))) {
    sendError(-32602, "params.name is missing");
    return;
  }
  arguments = JsonSpan{};
  if (jsonread::path(request, PATH_ARG, 2, v)) {
    const char a = jsonread::kind(v);
    if (a == '{') arguments = v;
    else if (a != 'n') { sendError(-32602, "params.arguments must be an object"); return; }
  }
  for (const Tool &w : TOOL_LIST) {
    if (strcmp(name, w.name) == 0) { w.fn(); return; }
  }
  sendError(-32602, "Unknown tool (see tools/list)");
}

// Origin check against DNS rebinding: allowed without Origin (agent, not a browser), otherwise only IP, localhost, *.local
static bool originAllowed() {
  const String o = srv->header("Origin");
  if (o.length() == 0) return true;
  const int a = o.indexOf("://");
  if (a < 0) return false;                               // also "null" (sandbox, file)
  String h = o.substring(a + 3);
  if (h.startsWith("[")) return true;                    // IPv6 address
  const int e = h.indexOf(':');
  if (e >= 0) h = h.substring(0, e);
  const int s = h.indexOf('/');
  if (s >= 0) h = h.substring(0, s);
  h.toLowerCase();
  if (h == "localhost" || h.endsWith(".local")) return true;
  uint8_t points = 0;
  for (size_t i = 0; i < h.length(); i++) {
    if (h[i] == '.') points++;
    else if (h[i] < '0' || h[i] > '9') return false;
  }
  return points == 3 && h.length() >= 7;
}

static void mcpPost() {
  strcpy(idText, "null");
  if (!originAllowed()) { srv->send(403, "text/plain", "Origin not allowed"); return; }
  const String &body = srv->arg("plain");
  const JsonSpan request{body.c_str(), body.length()};
  const char kind = jsonread::kind(request);
  if (kind == '[') { sendError(-32600, "Batch requests are not supported"); return; }
  if (kind != '{') { sendError(-32700, "Not a JSON object", 400); return; }

  JsonSpan v;
  const bool hasId = jsonread::field(request, "id", v) && jsonread::kind(v) != 'n';
  if (!hasId) {                                          // notification or response to us: nothing to do
    srv->send(202, "text/plain", "");
    return;
  }
  const char ia = jsonread::kind(v);
  if (v.n >= sizeof(idText) || !(ia == '"' || ia == '-' || (ia >= '0' && ia <= '9'))) {
    sendError(-32600, "id must be a number or text");
    return;
  }
  memcpy(idText, v.p, v.n);
  idText[v.n] = '\0';

  char methodName[40];
  if (!jsonread::field(request, "method", v) || !jsonread::asText(v, methodName, sizeof(methodName))) {
    sendError(-32600, "method is missing");
    return;
  }
  if (strcmp(methodName, "initialize") == 0) {
    initialize(request);
  } else if (strcmp(methodName, "ping") == 0) {
    resultStart();
    jsonf("{}");
    resultEnd();
  } else if (strcmp(methodName, "tools/list") == 0) {
    resultStart();
    jsonText(TOOLS, sizeof(TOOLS) - 1);
    resultEnd();
  } else if (strcmp(methodName, "tools/call") == 0) {
    callTool(request);
  } else {
    sendError(-32601, "Method not supported");
  }
}

static void mcpNotAllowed() {
  srv->sendHeader("Allow", "POST");
  srv->send(405, "text/plain", "MCP: POST only (no event stream)");
}

void mcpWebRoutes() {
  srv = &webServer();
  srv->on("/mcp", HTTP_POST, mcpPost);
  srv->on("/mcp", HTTP_GET, mcpNotAllowed);
  srv->on("/mcp", HTTP_DELETE, mcpNotAllowed);
}
