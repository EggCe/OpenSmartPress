#include "commands.h"

#include <math.h>
#include "config.h"
#include "message.h"
#include "settings.h"
#include "adc.h"
#include "filter.h"
#include "jobs.h"
#include "usb_output.h"
#include "motor.h"
#include "encoder.h"
#include "watchdog.h"
#include "version.h"
#include "press.h"
#include "batches.h"
#include "web/live_data.h"
#include "web/wifi_manager.h"

// Serial input
static char    line[COMMAND_MAX_LENGTH];
static uint8_t lineLen = 0;

static bool is(const char *cmd, const char *a, const char *b) {
  return strcmp(cmd, a) == 0 || strcmp(cmd, b) == 0;
}

static void showHelp() {
  msg.println(F("# ---------------- Commands (short / long form) ----------------"));
  msg.println(F("#  h | help               this help"));
  msg.println(F("#  i | info               current settings and status"));
  msg.println(F("#      cfg                send the #CFG line (conversion values)"));
  msg.println(F("#  t | tare [n]           zero point from n samples (default: approx. 2 s)"));
  msg.println(F("#  k | cal <g> [n]        calibrate with a known weight in grams"));
  msg.println(F("#  f | factor <c/g>       set the calibration factor directly (counts per gram)"));
  msg.println(F("#  r | rate <sps>         data rate: 2.5 5 10 15 25 30 50 60 100 500 1000 2000 3750 7500 15000 30000"));
  msg.println(F("#                         (rate names for a 7.68 MHz crystal; with 8 MHz x1.0417, e.g. 2000 -> 2083 SPS)"));
  msg.println(F("# fl | filter <s>         smoothing: moving average over s seconds (0..60, 0 = off)"));
  msg.println(F("#  m | mode <0..4>        0 off, 1 readable, 2 CSV (raw values), 3 plotter, 4 binary"));
  msg.println(F("#  n | noise [n]          noise analysis over n samples (default: approx. 5 s)"));
  msg.println(F("# nv | noisecmp [s] [sps ...]"));
  msg.println(F("#                         noise analysis for several data rates, s seconds each"));
  msg.println(F("#                         (default: 3 s; 100 500 1000 2000 3750 7500 15000 30000)"));
  msg.println(F("#  d | reg                register dump of the ADS1256"));
  msg.println(F("#  c | selfcal            self-calibration of the ADC (offset + gain)"));
  msg.println(F("#  s | save               store tare, factor and settings in flash"));
  msg.println(F("#  w | factory yes        load and save the factory settings"));
  msg.println(F("#  x | stop               abort the running job or switch the output off"));
  msg.println(F("#      init               initialise the ADS1256 again"));
  msg.println(F("#      ws <s>             length of the live statistics in the web UI (0.5..60 s)"));
  msg.println(F("#      mot                drive: status"));
  msg.println(F("#      mot cal            calibrate the stroke (endpoint calibration, needed after every power-on)"));
  msg.println(F("#      press              start a press (like the START button); 'press x' aborts it"));
  msg.println(F("#      sim [on|off]       simulation without a motor: force is calculated from the position"));
  msg.println(F("#      sim par | sim <name> <value>  simulation parameters (tool path fmin fmax noise crack peak)"));
  msg.println(F("#      batch              show batches; batch new <name> | select <no> | close | delete <no> yes"));
  msg.println(F("#      batch delpress <no> yes  delete press <no> of the active batch (the number is not reused)"));
  msg.println(F("#      mot down|up <mm>   jog; 'mot s <n>' = n steps (+ down)"));
  msg.println(F("#      mot zero|on|off    set position 0 / motor current on / off"));
  msg.println(F("#      mot stop           stop (also 'x' and the STOP button)"));
  msg.println(F("#      mp [name value]    show or set drive and press parameters (approach, vpress, vapproach, vreturn, hold, calreturn, compl, diestop, stopforce ...)"));
  msg.println(F("#      setup              state of the setup (assistant: web page /setup)"));
  msg.println(F("#      setup drive ok     mark direction and travel of the drive as checked (otherwise no 'mot cal'/pressing)"));
  msg.println(F("#      setup done | reset complete / reset the setup (then 's')"));
  msg.println(F("#      enc [0|off]        encoder test: count EA+/EB+ through dividers on GP10/GP11"));
  msg.println(F("#      wifi [on|off]      Wi-Fi status or switch it on/off"));
  msg.println(F("#                         ('wifi off' for noise measurements without radio; on again only over USB)"));
  msg.println(F("#      wifi ssid <SSID>   prepare the Wi-Fi credentials (case-sensitive) ..."));
  msg.println(F("#      wifi pw <password> ... password (empty = open network), 'wifi name <name>' = device name"));
  msg.println(F("#      wifi ok            ... save and connect (otherwise web page /wifi or hotspot)"));
  msg.println(F("#      wifi hotspot [off] open/close the setup hotspot (also: START+STOP at power-on)"));
  msg.println(F("#      wifi forget yes    delete the Wi-Fi credentials, open the hotspot"));
  msg.println(F("#      wd                 watchdog status, reason of the last restart, stack usage"));
  msg.println(F("#      wd test 0|1        make core 0 or 1 hang on purpose (watchdog test, causes a restart)"));
  msg.println(F("# Procedure: unload the cell -> 't' -> put the weight on -> 'k 5000' -> 's'"));
  msg.println(F("# ---------------------------------------------------------------"));
}

// Command 'setup': state of the first start-up (setup assistant /setup)
static void setupCommand(const char *a1, const char *a2) {
  if (!a1) {
    const WifiState w = wifiStatus();
    msg.println(F("# ---------------- Setup ----------------"));
    msg.printf("# 1 Wi-Fi:             %s\n", w.connected ? "connected" : (w.credentials ? "not connected" : "no credentials"));
    msg.printf("# 2 Scale calibrated:  %s (data rate %.0f SPS%s)\n", cfg.calibrated ? "yes" : "NO", ads.sampleRate(),
                ads.sampleRate() < 500.0f ? ", the drive needs at least 500" : "");
    msg.printf("# 3 Drive:             %s\n", mot.stepsPerMm > 0.0f ? "set up" : "NOT set up ('mp spmm')");
    msg.printf("# 4 Drive checked:     %s\n", (cfg.setupFlags & SETUP_DRIVE_CHECKED) ? "yes" : "NO ('setup drive ok')");
    msg.printf("# 5 Stroke calibrated: %s\n", motorEndpointCurrent() ? "yes (since power-on)" :
                                                (mot.calValid ? "earlier yes, not since power-on" : "NO ('mot cal')"));
    msg.printf("# Completed:           %s\n", (cfg.setupFlags & SETUP_DONE) ? "yes" : "NO ('setup done')");
    return;
  }
  if (drive::busy()) { msg.println(F("# Drive moving - only afterwards ('x').")); return; }
  if (strcmp(a1, "drive") == 0 && a2 && strcmp(a2, "ok") == 0) {
    if (mot.stepsPerMm <= 0.0f) { msg.println(F("# First set the steps per mm ('mp spmm').")); return; }
    cfg.setupFlags |= SETUP_DRIVE_CHECKED;
    msg.println(F("# Drive checked: direction and travel confirmed (save with 's')."));
    return;
  }
  if (strcmp(a1, "done") == 0) {
    const char *missing = !cfg.calibrated ? "calibrate the scale ('k <g>')"
                      : mot.stepsPerMm <= 0.0f ? "set up the drive ('mp spmm')"
                      : !(cfg.setupFlags & SETUP_DRIVE_CHECKED) ? "check the drive ('setup drive ok')"
                      : !mot.calValid ? "calibrate the stroke ('mot cal')" : nullptr;
    if (missing) { msg.printf("# Setup not complete yet: %s.\n", missing); return; }
    cfg.setupFlags |= SETUP_DONE;
    msg.println(F("# Setup completed (save with 's')."));
    return;
  }
  if (strcmp(a1, "reset") == 0) {
    cfg.setupFlags &= (uint8_t)~(SETUP_DRIVE_CHECKED | SETUP_DONE);
    msg.println(F("# Setup reset: assistant /setup, check the drive again (save with 's')."));
    return;
  }
  msg.println(F("# Usage: setup | setup drive ok | setup done | setup reset"));
}

static void showInfo() {
  msg.println(F("# ---------------- Status ----------------"));
  msg.printf("# Firmware:       %s (built %s)\n", FW_VERSION, fwDate());
  // Stepping from the ROM version (2 = A2, 3 = A3, 4 = A4); A2 has GPIO erratum E9 (see docs/hardware.md)
  msg.printf("# Processor:      RP2350 A%u (ARM), %lu MHz\n", (unsigned)rp2350_rom_version(),
              (unsigned long)(rp2040.f_cpu() / 1000000UL));
  msg.printf("# ADS1256:        %s\n", adsOk ? "ready" : "NOT initialised");
  if (adsOk) {
    msg.printf("# Data rate:      %.1f SPS (rate name %g, crystal %.3f MHz), PGA %u, range +-%.3f mV\n",
                ads.sampleRate(), ads.rateName(), ads.clockHz() / 1e6, ads.gain(), ads.fullScaleMicrovolts() / 1000.0);
    msg.printf("# Resolution:     1 count = %.4f nV\n", ads.microvoltsPerCount() * 1000.0);
    msg.printf("# Operation:      %s, SPI %.2f MHz\n",
                ads.isContinuous() ? "continuous mode (RDATAC, core 1)" : "STOPPED", ads.spiClock() / 1e6);
    msg.printf("# Ring buffer:    max. %lu of %lu used\n",
                (unsigned long)ads.ringMaximum(), (unsigned long)ADS1256::RING_SIZE);
    msg.printf("# Lost samples:   %lu (DRDY missed %lu, buffer full %lu, interrupt blocked %lu)\n",
                (unsigned long)ads.overruns(), (unsigned long)ads.lostDrdy(),
                (unsigned long)ads.lostFull(), (unsigned long)ads.lostGap());
  }
  if (cfg.filterMs == 0) {
    msg.println(F("# Smoothing:      off"));
  } else {
    msg.printf("# Smoothing:      %.3f s (%u blocks of %lu values)\n",
                filterSeconds(), filterBlocks(), (unsigned long)filterBlockLength());
  }
  msg.printf("# Output mode:    %u\n", cfg.mode);
  msg.printf("# Free heap:      %lu bytes\n", (unsigned long)rp2040.getFreeHeap());
  msg.printf("# Tare:           %.1f counts\n", cfg.tare);
  msg.printf("# Factor:         %.5f counts/g (%s)\n", cfg.factor,
              cfg.calibrated ? "calibrated" : "estimate, NOT calibrated");
  wifiInfo();
  watchdogInfo();
  {
    const drive::Status s = drive::status();
    msg.printf("# Drive:          %s, %s\n", drive::stateText(s.state),
                mot.stepsPerMm > 0.0f ? "set up ('mot' for details)" : "not set up ('mp spmm')");
  }
  msg.printf("# Setup:          %s\n", (cfg.setupFlags & SETUP_DONE) ? "completed" : "NOT completed ('setup')");
  msg.println(F("# -----------------------------------------"));
}

static void registerDump() {
  static const char *const NAMES[ADS1256::REG_COUNT] = {
    "STATUS", "MUX", "ADCON", "DRATE", "IO", "OFC0", "OFC1", "OFC2", "FSC0", "FSC1", "FSC2"
  };
  uint8_t r[ADS1256::REG_COUNT];
  bool continuousOk = false;
  if (!adcReadRegisters(r, continuousOk)) return;  // core 1 pauses RDATAC briefly
  if (!continuousOk) msg.println(F("# ERROR: continuous mode did not restart after reading ('init')."));

  msg.println(F("# ---------------- ADS1256 registers ----------------"));
  for (uint8_t i = 0; i < ADS1256::REG_COUNT; i++) {
    msg.printf("#  0x%02X %-6s = 0x%02X\n", i, NAMES[i], r[i]);
  }
  msg.printf("# STATUS: ID=%u, ORDER=%s, ACAL=%u, BUFEN=%u\n", r[0] >> 4,
              (r[0] & ADS1256::STATUS_ORDER) ? "LSB" : "MSB",
              (r[0] & ADS1256::STATUS_ACAL) ? 1 : 0, (r[0] & ADS1256::STATUS_BUFEN) ? 1 : 0);
  msg.printf("# MUX:    AINP=%u, AINN=%u (8 = AINCOM)\n", r[1] >> 4, r[1] & 0x0F);
  msg.printf("# ADCON:  CLKOUT=%u, SDCS=%u, PGA=%u\n", (r[2] >> 5) & 0x03, (r[2] >> 3) & 0x03, 1u << (r[2] & 0x07));
  msg.printf("# DRATE:  rate name %g = %.1f SPS\n", ADS1256::rateFromCode(r[3]),
              ADS1256::rateFromCode(r[3]) * ads.clockFactor());
  uint32_t ofc = ((uint32_t)r[7] << 16) | ((uint32_t)r[6] << 8) | r[5];
  uint32_t fsc = ((uint32_t)r[10] << 16) | ((uint32_t)r[9] << 8) | r[8];
  msg.printf("# OFC:    %ld (offset calibration)\n", (long)ADS1256::signExtend24(ofc));
  msg.printf("# FSC:    %lu (gain calibration)\n", (unsigned long)fsc);
  msg.println(F("# ---------------------------------------------------"));
}

static void showRates() {
  msg.print(F("# Valid data rates (rate names, SPS at 7.68 MHz):"));
  for (uint8_t i = 0; i < ADS1256::rateCount(); i++) msg.printf(" %g", ADS1256::rateByIndex(i));
  msg.println();
  if (fabsf(ads.clockFactor() - 1.0f) > 1e-4f) {
    msg.printf("# Crystal %.3f MHz: actual rate = rate name x %.4f (e.g. 2000 -> %.1f SPS)\n",
                ads.clockHz() / 1e6, ads.clockFactor(), 2000.0f * ads.clockFactor());
  }
}

void processCommand(char *text) {
  // 'wifi ...' before converting to lower case: SSID and password are case-sensitive
  while (*text == ' ' || *text == '\t') text++;
  if (strncasecmp(text, "wifi", 4) == 0 && (text[4] == ' ' || text[4] == '\t' || text[4] == '\0')) {
    wifiCommand(text + 4);
    return;
  }
  // Lower case; convert a German decimal comma to a point
  for (char *p = text; *p; p++) {
    if (*p == ',') *p = '.';
    else *p = (char)tolower((unsigned char)*p);
  }
  const uint8_t ARG_MAX = 18;
  char *arg[ARG_MAX];
  uint8_t argc = 0;
  char *cmd = strtok(text, " \t=");
  if (!cmd) return;
  while (argc < ARG_MAX && (arg[argc] = strtok(nullptr, " \t=")) != nullptr) argc++;
  char *a1 = argc > 0 ? arg[0] : nullptr;
  char *a2 = argc > 1 ? arg[1] : nullptr;

  // ----- always allowed -----
  if (is(cmd, "h", "help") || strcmp(cmd, "?") == 0) { showHelp(); return; }
  if (is(cmd, "i", "info")) { showInfo(); return; }
  if (strcmp(cmd, "cfg") == 0) { sendCfg(); return; }
  if (is(cmd, "x", "stop")) {
    if (drive::busy()) {           // the motor has priority
      drive::stop();
      msg.println(F("# Drive: STOP."));
      return;
    }
    if (jobRunning()) abortJob("by the user");
    else setMode(MODE_OFF);
    return;
  }
  if (strcmp(cmd, "mot") == 0) { motorCommand(a1, a2); return; }
  if (strcmp(cmd, "mp") == 0)  { motorParameter(a1, a2); return; }
  if (strcmp(cmd, "setup") == 0) { setupCommand(a1, a2); return; }
  if (strcmp(cmd, "enc") == 0) { encoderCommand(a1); return; }
  if (is(cmd, "m", "mode")) {    // also allowed during a job
    long m = -1;
    if (a1) {
      if (strcmp(a1, "off") == 0) m = MODE_OFF;
      else if (strcmp(a1, "readable") == 0) m = MODE_READABLE;
      else if (strcmp(a1, "csv") == 0) m = MODE_CSV;
      else if (strncmp(a1, "plot", 4) == 0) m = MODE_PLOTTER;
      else if (strncmp(a1, "bin", 3) == 0) m = MODE_BINARY;
      else if (isdigit((unsigned char)a1[0])) m = strtol(a1, nullptr, 10);
    }
    if (m < MODE_OFF || m > MODE_BINARY) {
      msg.println(F("# Usage: m <0..4>  (0 off, 1 readable, 2 CSV, 3 plotter, 4 binary)"));
      return;
    }
    setMode((uint8_t)m);
    return;
  }
  if (strcmp(cmd, "sim") == 0) {
    if (a1 && strcmp(a1, "on") == 0)       motorSetSimulation(true);
    else if (a1 && strcmp(a1, "off") == 0) motorSetSimulation(false);
    else motorSimParameter(a1 ? a1 : "par", a2);
    return;
  }
  if (strcmp(cmd, "press") == 0) {
    if (a1 && strcmp(a1, "x") == 0) { drive::stop(); msg.println(F("# Drive: STOP.")); return; }
    pressStart("command");
    return;
  }
  if (strcmp(cmd, "batch") == 0) {
    if (!a1) { batchesInfo(); return; }
    // Name/note may contain spaces: join everything from the second word on again
    char text[64] = "";
    for (uint8_t i = 1; i < argc; i++) {
      if (i > 1) strlcat(text, " ", sizeof(text));
      strlcat(text, arg[i], sizeof(text));
    }
    if (strcmp(a1, "new") == 0)  { batchNew(text[0] ? text : "Batch", ""); return; }
    if (strcmp(a1, "close") == 0)   { batchClose(); return; }
    if (strcmp(a1, "select") == 0 && a2) { batchSelect((uint16_t)strtoul(a2, nullptr, 10)); return; }
    if (strcmp(a1, "delete") == 0 && a2) {
      if (argc < 3 || strcmp(arg[2], "yes") != 0) { msg.printf("# To confirm: batch delete %s yes\n", a2); return; }
      batchDelete((uint16_t)strtoul(a2, nullptr, 10));
      return;
    }
    if (strcmp(a1, "delpress") == 0 && a2) {                  // delete a press of the active batch
      if (!batchActive()) { msg.println(F("# No active batch.")); return; }
      if (argc < 3 || strcmp(arg[2], "yes") != 0) { msg.printf("# To confirm: batch delpress %s yes\n", a2); return; }
      if (pressRunning() || drive::busy()) { msg.println(F("# Drive moving - delete only at standstill.")); return; }
      batchDeletePress(batchActive(), strtoul(a2, nullptr, 10));
      return;
    }
    msg.println(F("# Usage: batch | batch new <name> | batch select <no> | batch close | batch delete <no> yes | batch delpress <press> yes"));
    return;
  }
  if (strcmp(cmd, "wd") == 0) {
    if (!a1) { watchdogInfo(); return; }
    const bool k0 = a2 && strcmp(a2, "0") == 0, k1 = a2 && strcmp(a2, "1") == 0;
    if (strcmp(a1, "test") != 0 || !(k0 || k1)) { msg.println(F("# Usage: wd  or  wd test 0|1")); return; }
    if (drive::busy()) { msg.println(F("# Drive moving - test only afterwards ('x').")); return; }
    flushOutput();
    watchdogTest(k1 ? 1 : 0);
    return;
  }
  if (strcmp(cmd, "ws") == 0) {
    float s = a1 ? strtof(a1, nullptr) : 0.0f;
    if (!a1 || !isfinite(s) || s < 0.5f || s > 60.0f) { msg.println(F("# Usage: ws <0.5..60>  (seconds)")); return; }
    webStatSec = s;
    webStatReset();
    msg.printf("# Live statistics in the web UI over %.1f s.\n", webStatSec);
    return;
  }
  if (is(cmd, "fl", "filter")) {  // Smoothing, also during a job (jobs use raw values)
    float s = -1.0f;
    if (a1 && strcmp(a1, "off") == 0) s = 0.0f;
    else if (a1) s = strtof(a1, nullptr);
    if (!isfinite(s) || s < 0.0f || s > FILTER_MAX_MS / 1000.0f) {
      msg.printf("# Usage: fl <seconds 0..%u>   e.g. 'fl 0.5', 'fl 0' or 'fl off' = no smoothing\n",
                  FILTER_MAX_MS / 1000u);
      return;
    }
    cfg.filterMs = (uint16_t)lroundf(s * 1000.0f);
    filterReset();
    if (cfg.filterMs == 0) {
      msg.println(F("# Smoothing off (every raw value is shown directly). Save with 's'."));
    } else {
      msg.printf("# Smoothing: moving average over %.3f s = %lu values at %.1f SPS. Save with 's'.\n",
                  filterSeconds(), (unsigned long)filterBlocks() * filterBlockLength(), ads.sampleRate());
    }
    sendCfg();
    return;
  }
  // All following commands stop the ADC, write to flash or change tare/factor:
  // not during a move (force monitoring!)
  if (drive::busy()) {
    msg.println(F("# Drive moving - command only possible afterwards (stop with 'x')."));
    return;
  }
  if (jobRunning()) {
    msg.println(F("# A job is still running - not possible now, abort it with 'x'."));
    return;
  }
  if (strcmp(cmd, "init") == 0) { initADS(); return; }

  // ----- Commands without the ADC -----
  if (is(cmd, "f", "factor")) {
    float f = a1 ? strtof(a1, nullptr) : 0.0f;
    if (!a1 || !isfinite(f) || f == 0.0f) { msg.println(F("# Usage: f <counts per gram>, any value except 0")); return; }
    cfg.factor = f;
    cfg.calibrated = 1;
    driveSend(drive::CommandType::PARAM, 0);
    msg.printf("# Calibration factor set: %.5f counts/g (save with 's')\n", cfg.factor);
    sendCfg();
    return;
  }
  if (is(cmd, "s", "save")) {
    flushOutput();
    msg.println(saveSettings() ? F("# Settings saved in flash.")
                                          : F("# ERROR: saving to flash failed!"));
    return;
  }
  if (is(cmd, "w", "factory")) {
    if (!a1 || strcmp(a1, "yes") != 0) {
      msg.println(F("# This deletes tare and calibration! To confirm, enter 'w yes'."));
      return;
    }
    uint8_t mode = cfg.mode;     // keep the output mode
    defaultSettings();
    driveSend(drive::CommandType::PARAM, 0);
    filterReset();
    if (adsOk) setRate(cfg.drateCode, false);
    flushOutput();
    msg.println(saveSettings() ? F("# Factory settings loaded and saved.")
                                          : F("# ERROR: factory settings loaded, but saving FAILED."));
    cfg.mode = mode;
    sendCfg();
    return;
  }

  // ----- Commands that need the ADC -----
  if (!adsOk) {
    msg.println(F("# ADS1256 not initialised - command not possible (try 'init') or unknown ('h')."));
    return;
  }

  if (is(cmd, "t", "tare")) {
    uint32_t n = a1 ? strtoul(a1, nullptr, 10) : defaultN(2.0f, 20);
    startJob(JOB_TARE, n);
    return;
  }
  if (is(cmd, "k", "cal")) {
    float g = a1 ? strtof(a1, nullptr) : 0.0f;
    if (!a1 || !isfinite(g) || g <= 0.0f) { msg.println(F("# Usage: k <weight in grams> [n]   e.g. 'k 5000'")); return; }
    if (g > ALARM_LIMIT_G) { msg.println(F("# Weight is above 120 % of the rated load - refused.")); return; }
    uint32_t n = a2 ? strtoul(a2, nullptr, 10) : defaultN(2.0f, 20);
    startCalibration(g, n);
    return;
  }
  if (is(cmd, "n", "noise")) {
    uint32_t n = a1 ? strtoul(a1, nullptr, 10) : defaultN(5.0f, 100);
    startJob(JOB_NOISE, n);
    return;
  }
  if (is(cmd, "nv", "noisecmp")) {
    float sek = a1 ? strtof(a1, nullptr) : 3.0f;
    if (!isfinite(sek) || sek < 0.5f || sek > 600.0f) {
      msg.println(F("# Usage: nv [seconds 0.5..600] [sps sps ...]   e.g. 'nv 5 500 1000 2000'"));
      return;
    }
    float rates[COMPARE_MAX];
    uint8_t count = 0;
    for (uint8_t i = 1; i < argc && count < COMPARE_MAX; i++) {
      uint8_t code;
      float sps = strtof(arg[i], nullptr);
      if (!ads.codeForRate(sps, code)) {
        msg.printf("# Invalid data rate '%s'.\n", arg[i]);
        showRates();
        return;
      }
      rates[count++] = ADS1256::rateFromCode(code);   // as rate name
    }
    if (count == 0) {
      for (float r : COMPARE_DEFAULT) rates[count++] = r;
    }
    startCompare(sek, rates, count);
    return;
  }
  if (is(cmd, "r", "rate")) {
    uint8_t code = 0;
    float sps = a1 ? strtof(a1, nullptr) : 0.0f;
    if (!a1 || !ads.codeForRate(sps, code)) { showRates(); return; }
    // blocks for the duration of the self-calibration (approx. 0.3 s at 10 SPS)
    if (setRate(code, true) && ADS1256::rateFromCode(code) > 2000.0f && cfg.mode != MODE_BINARY && cfg.mode != MODE_OFF) {
      msg.println(F("# Note: above 2000 SPS use the binary mode ('m 4') to record data over USB."));
    }
    return;
  }
  if (is(cmd, "d", "reg")) { registerDump(); return; }
  if (is(cmd, "c", "selfcal")) {
    bool ok = adcSelfCalibration();                     // core 1 pauses RDATAC briefly
    filterReset();
    msg.println(ok ? F("# Self-calibration of the ADC completed.") : F("# ERROR: DRDY timeout during self-calibration."));
    return;
  }

  msg.printf("# Unknown command '%s' - 'h' shows the help.\n", cmd);
}

// ===========================================================================
// Collect characters, execute the command at the end of the line (non-blocking)
// ===========================================================================
void readSerial() {
  while (Serial.available() > 0) {
    char c = (char)Serial.read();
    if (c == '\r' || c == '\n') {
      if (lineLen > 0) {
        line[lineLen] = '\0';
        lineLen = 0;
        processCommand(line);
      }
    } else if (lineLen < sizeof(line) - 1) {
      line[lineLen++] = c;
    }
  }
}
