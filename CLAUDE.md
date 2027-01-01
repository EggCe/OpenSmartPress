# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Project

**Target:** Raspberry Pi Pico 2 W (RP2350, ARM) only — the Pico W / RP2040 version is discontinued. No RP2040 `#if`
guards; `src/config.h` stops the build (`#error`) for any other board or RISC-V. Open items (hardware checks, encoder
wiring) are in `TODO.md` — nothing has been verified on a Pico 2 W yet.

Firmware for a Raspberry Pi Pico 2 W (RP2350) that reads a 50 kg load cell through an ADS1256 24-bit ADC, drives a
Nema-23 closed-loop stepper (HB808C driver), and runs a production press process: every press is recorded as a
force-over-path curve with statistics, stored in sessions on the Pico's flash, and shown/exported via a web UI over WLAN.
`README.md` is the authoritative user documentation (wiring, commands, data formats, file layout); keep it in sync when
commands, pins, HTTP endpoints, the USB protocol or the file structure change. The hardware/wiring sections describe
the control board (`pcb/`): connections are given per terminal (J1 supply, J2 HB808C, J3 load cell, J4 buttons,
J5 extension) — keep them in sync with `pcb/werkzeug/entwurf.py`. On the board, PUL/DIR/ENA are low-side AO3400A
MOSFETs driven by the GPIO (pin high = optocoupler on → `mp inv 0`). New commands also go into
`showHelp()` in `src/commands.cpp` and the command tables in `help.md`/`help.de.md` (user help, linked from the web UI's
"Help" button via GitHub; there is no help page on the Pico anymore).

**Bilingual docs and UI:** `README.md`, `help.md` and `docs/hardware.md` are English (the default on GitHub);
`README.de.md`, `help.de.md` and `docs/hardware.de.md` are the German versions — every change to one must be made to
the other (same structure; the web UI's "Help" buttons link `help.md` by default and `help.de.md` via `data-href-de`,
e.g. `help.md#pressing` / `help.de.md#pressen`, so keep those anchors). The web UI is written
in English; `src/web/pages/language.h` (served as `/language.js`) translates it in the browser (DE/EN switch,
localStorage `osp_language`): static text/`title`/`placeholder` via the `GERMAN` dictionary (key = English text with
collapsed whitespace; one English text = one German text, so two meanings need two English texts), strings built in JS via `T("… {0} …", v)`, firmware strings (`stateText`, `stopText`,
`pressReady` reasons) via `TF()`; numbers/dates via `LOC()`, never a hard-coded `"de-DE"`. New UI text needs a
`GERMAN` entry (must stay valid JSON); `python tools/check_language.py` (run in CI) reports missing ones. New
firmware texts shown in the UI are English and get their German text in `FIRMWARE_GERMAN` by hand; pages compare some of them
(the stop texts of the stiffness check in `device.h`, `m.stop` in `setup.h`, `MSG_ERROR`/`MSG_WARN` in three pages). Don't name a local variable
`T`, `TF`, `LOC` or `LANG` in page scripts. Serial/log messages and commands are English in both UI
languages, and so are the keys of `/batch/export`.

**Hardware data:** datasheet values of the parts (load cell accuracy, overload limits, excitation range, …) and what
they mean for this setup are in `docs/hardware.md`. Read it before changing limits in `src/config.h`, force
thresholds or accuracy claims; add new parts' datasheets there.

**Language:** Everything is English (code, comments, file names, commands, routes, JSON/`#CFG` keys, MCP, tools,
workflows): write new code in English with the terms of `docs/glossary.md`, which also lists the old German names.
German on purpose: the translation (`GERMAN`, `*.de.md`), `TODO.md`, `pcb/` (generator, README) and **stored data whose
keys must not change**: `/s/<id>/zusatz.json` (keys `lad`, `sort`, `stand`, … and metric names such as `pmittel`),
the marker `import.lauf`, `/einst.bin`, `/steif.json` (file name; content v2 English, v1 is still read), the browser
databases (`opensmartpress`: stores `roh`/`kurve`; companion `wz_begleiter`: store `lose`) with their record keys. Old
`.wza` archives and extra data files (`"typ":"waegezelle-zusatz"`, v1) must stay importable. The pages migrate
`wz_*` localStorage entries to `osp_*` once (`osp_migrated`, in `language.h`); `/presse`, `/geraet`, `/einrichtung`
and `/wlan` redirect to the new addresses (`webRedirect()`).

## Build / run

- Arduino sketch; the folder must be named `OpenSmartPress`. All code except `setup/loop/setup1/loop1` lives in `src/`,
  which Arduino compiles recursively. The `.ino` includes headers as `"src/..."`; files inside `src/` include each other
  with relative paths (`"../adc.h"` from `src/web/`).
- Core: "Raspberry Pi Pico/RP2040/RP2350" by Earle Philhower **6.4.0**, board "Raspberry Pi Pico 2W", CPU
  Architecture **"ARM"**, Flash Size **"4MB (Sketch: 2MB, FS: 2MB)"** (LittleFS holds the sessions; the EEPROM sector
  is the same in every partition option). No extra libraries.
- `wifi_credentials.h` (git-ignored, sketch root) is optional (`__has_include`): development defaults used while no
  `/wlan.bin` exists. Only `src/web/wifi_manager.cpp` includes it; CI builds without it (product configuration).
- Compile check (arduino-cli is installed at `~/bin/arduino-cli`, core already installed):
  ```
  ~/bin/arduino-cli compile --fqbn rp2040:rp2040:rpipico2w:arch=arm,flash=4194304_2097152 --warnings all --build-path build .
  python tools/check_ram.py build
  ```
  Must build without compiler warnings. Reference size: ~640 KB of 2 MB flash, ~406 KB of 512 KB static RAM (~118 KB
  left for heap/stack — the IDE's "low memory" notice above 75 % is expected; `raw[RAW_N]` is 128 KB, the press
  recording ring `samples[SAMPLES_N]` 96 KB; CI fails above 410 000 bytes; `wd` shows both cores' stack
  high-water marks). `tools/check_ram.py` disassembles the build and fails if any `.time_critical` function of the
  sketch (or anything it calls) branches into flash or a veneer. Upload: same FQBN with `upload -p COMx` (or the
  Arduino IDE).
- Host tests: `sh tests/host/run.sh` (g++; on this Windows machine `wsl -e sh tests/host/run.sh`). They cover the
  Arduino-free headers `checksum.*`, `frame.h`, `welford.h`, `drivers/SensorGuard.h`,
  `drivers/DieStopGuard.h`, `drivers/LoadFilter.h`, `archive.h`, `json_reader.h`,
  `zero_point.h` — keep those free of
  `<Arduino.h>` and put new pure logic there with a test. `.github/workflows/firmware.yml` runs the tests and the
  compile check (no warnings, RAM limit, `check_ram.py`). Everything else is verified on hardware via the serial monitor (newline
  line ending; `h` = help, `i` = status) or the web UI at `http://opensmartpress.local/`.
- **Releases:** a tag `v*` makes `.github/workflows/firmware.yml` write `fw_version.h` (git-ignored, sketch root,
  read by `src/version.h`: `FW_VERSION`, else `"dev"`; CI commits get `dev-<sha7>`) and publish
  `opensmartpress-<tag>-pico2w.uf2` + `.sha256` as a GitHub release (hyphen in the tag = pre-release). The version goes
  out in the boot banner, `i`, `#CFG fw=/fw_date=`, `/press/status` (`fw`, `fwd`), MCP `device_status` and
  `serverInfo.version`. Flashing a UF2 keeps LittleFS as long as the flash layout stays the same.
- **Companion** (`companion/`, README.md/README.de.md): smartphone PWA for the range, built by
  `python tools/build_companion.py` from `press.h`/`style.h`/`language.h` into `companion/dist/` (git-ignored,
  CI publishes `main` via GitHub Pages). `router.js` answers the page's Pico routes from IndexedDB – a new route the
  press page fetches needs an answer there; device-only cards are hidden by id in `companion.css`; companion texts
  (`toolbar.html`, `tx("…")` in `router.js`) are checked by `check_language.py`. Return path =
  `batch_NNNN_extra.json`, merged three-way by "Import additional data …" (`mergeExtra()` in `press.h`, batch
  found via `/batches` `et`). Keep the file format in both READMEs in sync.
- Production use is web-only: there are no desktop/PC programs. `tools/` holds only build/CI helpers and the
  `motortest` bring-up sketch.

## Control board (`pcb/`)

KiCad 10 project `pcb/steuerplatine/` for a JLCPCB-assembled carrier board (Pico 2 W on sockets, ADS1256,
LT3042, 24 V). It is generated, not hand-drawn: `pcb/werkzeug/entwurf.py` holds parts, nets, placement and LCSC
numbers; `platine_erzeugen.py` writes schematic + unrouted board (**overwrites routing**), `routen.py --behalten`
routes with Freerouting 2.5 (Java 25) and runs `nachbearbeiten.py`, `jlcpcb_export.py <version>` writes Gerber/BOM/CPL to
`fertigung/<version>/`. **Released fabrication files are never overwritten**: every change gets a new version folder
(the script refuses an existing one) and a git tag `steuerplatine-<version>` on release; v1.0 = `fertigung/v1.0/`. Run them with KiCad's python (`C:/Program Files/KiCad/10.0/bin/python.exe`). Value/LCSC-only changes:
`platine_erzeugen.py --nur-felder`. After every change: ERC, DRC with `--schematic-parity` must be clean. Status,
part choices, bring-up and open checks are in `pcb/README.md` (German). The board uses an 8 MHz ADS1256 crystal
(`ADS_CLOCK_HZ` in `src/config.h`, 7680000 for the old module): rate names ("Stufe", DRATE table) stay the 7.68 MHz
values, `ads.sampleRate()` returns the actual rate (× fCLKIN/7.68 MHz), `ads.rateName()` the name; `#CFG`/`/data` carry both.

## Architecture

### Dual-core split (the central design constraint)
- **Core 1** (`setup1`/`loop1` in the `.ino`) owns all ADS1256 access and the motor: `loop1()` calls
  `drive::step()` and `adcCore1Step()`. The DRDY ISR must be attached from core 1, which is why
  `startContinuous()` runs inside the core-1 mailbox handler.
- **Core 0** (`setup`/`loop`) does processing, USB, WLAN and the web server. WLAN code may only run on core 0
  (arduino-pico without FreeRTOS).
- **Core 0 → core 1 ADC jobs** (`src/adc.cpp`): single-slot mailbox (`volatile adcOp` + `__dmb()` barriers); core 0
  busy-waits in the private `adcExecute()`. Public wrappers: `initADS`, `setRate`, `adcSelfCalibration`,
  `adcReadRegisters`. Never call `ads.*` configuration methods from core 0; add a new `OP_*` and wrapper in `adc.cpp`.
- **Core 1 → core 0 samples** flow through the driver's ring buffer (4096 entries, sequence number + timestamp; gaps
  are counted as lost samples). `fetchSamples()` (`src/processing.cpp`) drains it and runs the per-sample
  pipeline: filter → overload/clip monitoring → web live data → running job → USB output.
- **Motor**: `src/drivers/Drive.*` runs on core 1; core 0 only uses `send()`, `stop()`, `status()`,
  `getEvent()`, `busy()`. `src/motor.cpp` converts force limits from grams to counts (tare/factor) and
  sends them in `drive::Param` with every command. `drive::sampleIsr()` is the ADS1256 DRDY callback, so a
  downward move stops within one step on contact/max force — keep that path short and allocation-free.
- **Interrupt code lives in RAM** (`__not_in_flash_func`): `ADS1256::isrRaw/isrRead` (raw GPIO handler via
  `gpio_add_raw_irq_handler`, SPI read via registers — not `attachInterrupt`/`SPI.transfer`), `drive::sampleIsr`,
  `pwmIsr`, `halt`. The flash cache is shared with core 0 (WLAN). Anything new called from these paths must be
  inline or RAM-placed too (`tools/check_ram.py` checks for branches into flash veneers). Watch out: SDK inlines
  that branch on the RP2350's 48 GPIOs (e.g. `gpio_get`) get outlined into flash with `-Os` — read `sio_hw->gpio_in`
  directly (`pinLevel()` in `ADS1256.cpp`). The Cortex-M33 has hardware divide and a single-precision FPU, but keep
  float math to the simulation path (FPU context stacking adds ISR latency) and 64-bit division (library call) to
  the lost-sample path.
- **RP2350 erratum E9:** internal pull-downs can latch an input at ~2 V — don't use `gpio_pull_down`/`INPUT_PULLDOWN`;
  use pull-ups or an external pull-down ≤ 8.2 kΩ (details in `docs/hardware.md`).
- **Sensor fault** (`drivers/SensorGuard.h`, checked in `sampleIsr()` on the raw counts): clipped (same limit as
  `ADS1256::CLIP_LIMIT`, `static_assert` in `adc.cpp`) or 64 identical raw values → `StopReason::SENSOR` stops every
  downward move and `startMove()` refuses new ones; upward moves stay allowed. Not checked in simulation. Core 1
  reports changes as `EventType::SENSOR` from `loop1` (never call `report()` from an ISR — one producer context).

- **Tare/factor changes** must reach core 1: send `CommandType::PARAM` after changing `cfg.tara`/`cfg.faktor`.
  `applyParameters()` converts the load filters (`drivers/LoadFilter.h`) to the new tare, because the contact search
  takes its reference from them right away.

### Press process and sessions
- **Core 1** (`Drive.cpp`, `CommandType::PRESS`): states `PR_APPROACH` (rapid to `pressApproach`) → `PR_PRESSING`
  (`vPressMmS` to `pressEnd` = `mot.calEnd`, max force ends early) → `PR_HOLDING` → `PR_RETURN`; events
  `PRESS_DONE`/`PRESS_ERROR`. Compliance compensation (`mp compl` µm/N in `Settings::compliance1000`, 0 = off):
  core 0 sends `Param::comp*`/`block*`/`pressEndMax` (`setCompensation()` in `motor.cpp`); `sampleIsr()` stops
  `PR_PRESSING` where `pos − (load − calForce) × compliance ≥ pressEnd` (`StopReason::TARGET`) or on a frame-steep force
  rise before it (`StopReason::DIE_STOP`, `drivers/DieStopGuard.h`: 0.08 mm window within 0.5 mm, no shorter one: force
  ripple triggered it; at the stop the compensated target recedes as fast as the motor moves, so without it only max force ends the
  move). `mp diestop 1` (`OPTION_DIE_STOP` in `Settings::setupFlags`, needs `compl`) ignores the target and goes on to the
  detected stop, at most `DIE_STOP_RESERVE_MM` beyond it (`Param::pressBeyond`), then presses on by `mp stopforce`
  (`PressSettings::stopForceG`, former upper half of `holdMs`, `DieStopGuard::seat()`); without a detected stop the press
  is saved as `PRESS_NOT_SEATED`. The recording range runs to `motorPressEndMax()`. During pressing/holding `sampleIsr()` pushes `{t, pos, load counts, phase}` into an
  SPSC ring (`getRecorded()`), so force and position come from the same ISR.
- **Core 0** (`src/press.cpp`): start checks (`pressReady()` — includes "stroke calibrated this power cycle",
  `motorEndpointCurrent()`), bins samples into ≤ `PRESS_POINTS_MAX` path segments, computes per-press statistics
  exactly from all samples, saves after the return stroke. Path = mm relative to the tool endpoint (position 0).
- **Storage** (`src/batches.cpp`, LittleFS): `/s/<id>/meta.bin`, `index.bin` (all `PressHeader`s), `pNNNN.bin`
  (`PressHeader` 128 B + `PressPoint` 4 B each, ≤ 1984 points = 8064 B ≤ two flash blocks, `static_assert`). The browser parses these with `DataView`
  (`src/web/pages/press.h`): changing `PressHeader` means updating the JS offsets and `PRESS_VERSION`.
  A deleted press (`batchDeletePress`, `batch delpress`, `POST /batch a=delete_press`) stays in `index.bin` as a
  tombstone (`status = PRESS_DELETED`, `punkte = 0`) and its `pNNNN.bin` is removed: index entry i stays press
  i+1 and numbers are never reused (new nr = entries + 1). Page, export and session counts skip tombstones.
  `zusatz.json` (≤ `BATCH_EXTRA_MAX` 16 KB, `GET/POST /batch/extra`, `batchWriteExtra()` atomic via
  `zusatz.neu`) is owned by the press page: load data, sorting limits, next case number, per press nr
  `{h case, v MV [m/s], c CBTO, f flyer, b remark}`, range data `stand` (companion). The Pico only checks the `{ }` frame and embeds it as
  `batch.extra` in the JSON export; the body arrives as arg `plain` and sits in the heap twice, hence the cap.
- **Batch archive** (`.wza`, `src/archive.h`): `GET /batch/archive?id=` streams every file of `/s/<id>/` unchanged
  (header + name/size/content/CRC-32 per file), `POST /batch/import` takes it as a raw body (`webImportData()`, the
  WebServer's raw handler, `background()` per chunk) and `ArchiveReader` feeds `ImportSink` in `batches.cpp`: new
  folder with marker `import.lauf`, `meta.bin` (with the new number; the old one if free) written last, anything
  half-done removed (also at boot). New files in a session folder must be accepted in `ImportSink::beginFile()`.
- **Reloading analysis** (all in the press page): mean plateau force (default sorting value), compression (rise above
  the extended plateau line), hold relaxation, frame compliance; class A/B/reject around median or target (`SI`,
  `classOf()`), histogram, strings, Cpk, chronograph CSV import, value ↔ MV correlation, session comparison (Welch t /
  F test via `betai()`). Metrics for MV/CBTO read the global `Z`; `withExtra()` swaps it for the comparison session.
- **Flash writes pause core 1** (ADC ISR, step counting). All writes go through `batches.cpp`, which refuses while
  `drive::busy()`, and call `watchdogHold()` + `sampleTimeoutRestart()` afterwards.
- Web UI layout: `/` is the main page `press.h` with three hash views (`#seating`, `#analysis`,
  `#settings`; plus `#range` = range view, only with `body.companion` in the companion, class `onlyCompanion`; `applyHash()` opens the view containing any other anchor), `/setup` is `setup.h`
  (setup assistant, see below), `/device` is `device.h` (scale & drive, developer mode only), `/wifi` is
  `wifi.h`. The UI uses
  reloading terms (press = Patrone, session = Los, tool = Matrize, plateau force = Halsdruck, insertion peak =
  Losbrechkraft, manufacturer lot = Charge); commands, log, firmware texts and formats keep the technical names
  (firmware reasons are mapped for display in `FIRMWARE_GERMAN`). Colour scheme: `osp_theme` = "" (system) / "light" / "dark",
  tokens in `style.h` (light values exist twice: `[data-theme="light"]` and the `prefers-color-scheme` block; canvas
  code reads `--accent`, `--accentRgb`, `--warnRgb`, `--errorRgb`, `--bright` etc., keep those names). Charts in a hidden view are skipped
  (`visible()`).
- **First start-up and developer mode:** `Settings::setupFlags` (former reserve byte) holds `SETUP_DRIVE_CHECKED`
  (direction and steps/mm confirmed, `setup drive ok`; without it `mot cal` and `pressReady()` refuse unless
  simulating; `mp spmm/dir/inv` with a new value clears it) and `SETUP_DONE` (`setup done`); both go out as `setup`
  in `/data` (`cfg`) and `/press/status`. The main page redirects to `/setup` while `SETUP_DONE` is missing
  (not in developer mode, not after "Later", sessionStorage `osp_setup_later`). The assistant (safety → WLAN →
  scale → drive `mp` → direction/travel check → `mot cal` → `setup done`) gates every move behind a checklist.
  Developer mode = localStorage `osp_developer`: elements with class `onlyDev` (simulation, log/command line, link to
  `/device`) are hidden without it, and `device.h` redirects to `/#cardDeveloper`. Keep safety-relevant checks in the
  firmware; the page only guides.
- Web: main page routes in `src/web/press_web.cpp` (status, sessions, binary curves, CSV/JSON export). Long
  responses call `background()` = `webBackground()` (feed watchdog, drain ADC samples, `pressStep()`). JSON helpers `jsonStart/jsonf/jsonEnd` live in
  `webserver.cpp`. The START button (GP6) starts a press; calibration only via web/`mot cal`.
- **MCP for AI agents** (`src/web/mcp_web.cpp`, `POST /mcp`): stateless MCP "Streamable HTTP" (JSON-RPC 2.0, plain
  `application/json` answers, no SSE; `GET` → 405), requests parsed with `json_reader.h` (no heap, no recursion).
  Tools are **read-only by design** (no moving, pressing, settings, deleting) — that is why `/mcp` is the one POST
  route without `webWriteAllowed()`; it checks `Origin` instead (DNS rebinding: only IP, `localhost`, `*.local`).
  A tool writes its JSON with `jsonf` between `toolStart()`/`toolEnd()`, which switch on `jsonEscaping()`
  so the JSON becomes the escaped `text` of the result; inner strings via `textContent()` (keeps valid UTF-8).
  `batch_overview`/`press_curve` refuse while the drive moves (like the export). `measurement_diagnosis` reads the
  live statistic, the last `n`/`nv` results (`lastNoiseAnalysis`, `lastNoiseCompare` in `jobs.cpp`),
  the zero-point ring (`zero_point.h`, fed per sample in `processAdcSample()` while the drive is idle and no job
  runs: 240 × 2 min, 2.9 KB RAM) and the stiffness: preferably `/steif.json` (last stiffness check, written by
  `device.h` via `POST /stiffness` after every completed check, `writeStiffness()` in `batches.cpp`, layout
  in the README – keep `sfSaveOnPico()`, `sendStiffness()` and the README in sync), else the stroke
  calibration only with ≥ 0.05 mm / 20 N beyond the contact. Tool names/fields are English and listed in
  `TOOLS` (must stay valid JSON, `python tools/check_mcp.py` in CI); the datasheet values in `device_config` mirror `docs/hardware.md`.
  New tools go into `TOOLS`, `TOOL_LIST` and the MCP section of both READMEs.
- **Simulation** (`sim on`, RAM only): `Param::simulation` makes `sampleIsr()` replace the measured load with a
  model (`simLoad()` in `Drive.cpp`: virtual tool + per-press workpiece, peak force range, noise, crack rate,
  insertion peak). Model parameters live in `SimSettings` (`motor.cpp`, RAM only, `sim <name> <value>`), go to core 1 in
  `Param::sim*`, are reported as `simp` in `/press/status`, and the press page's "Parameter …" dialog remembers them
  in localStorage and re-sends them on `sim on`. Step pulses still
  run, so the whole state machine is exercised without a motor; the ADC still clocks the samples. Saved presses carry
  `PressHeader::simulated`. New `drive::StopReason` values go at the end and into `REASONS` in `press.h` (stored as
  `PressHeader::endReason`).
- **Raw press data for the browser**: `processSample()` also packs every sample into `raw[RAW_N]` (`RawSample`,
  8 B: t in 4 µs, load int24, position 23 bit + hold bit; 128 KB). `GET /press/raw` serves it (48-byte header, see
  `press_web.cpp`); `press.h` (web page) polls it during a press, stores raw samples + a per-step curve in IndexedDB
  and prefers that curve when `n === PressHeader::samples`. Analysis smooths raw curves to the Pico segment width so
  statistics stay comparable. Format changes must be made in `press.cpp`, `press_web.cpp` and the page together.
- Settings block `PressSettings` (third block of `/einst.bin`): `approach`, `vpress`, `hold`, `vapproach`, `vreturn` via `mp`.
  `approach` is capped to `PRESS_PATH_MAX_MM` (45 mm = largest stroke, default `PRESS_PATH_DEFAULT_MM` 5 mm, `config.h`;
  values are clamped on load); the ≤ 1984 Pico curve points spread over this path, so it should be set tightly.
  `mp calreturn` (`MotorSettings::calReturn100`) sets where core 1 stops after stroke calibration: that many mm above the
  contact, at most `strokeMm` (may be above the calibration start), 0 = back to the start position.

### Module conventions
- Module state is `static` inside its `.cpp`; other modules use functions. Exceptions (shared via `extern`): `ads`,
  `adsOk` (adc), `cfg`, `mot`, `pres` (einstellungen), `msg`/`webLog` (meldung), `wifiOn` (wlan), and the read-only web data
  in `src/web/live_data.h`.
- Pins and hardware limits live only in `src/config.h`.
- All user-facing text goes through `msg` (`Message : Print`), which writes to USB **and** the web log ring buffer.
  Messages start with `#` so they can be interleaved with binary/CSV frames. `sendCfg()` emits the machine-readable
  `#CFG k=v …` line (documented in the README) — keep its keys stable.
- Long operations (tare, calibration, noise analysis, multi-rate comparison `nv`) are non-blocking jobs in
  `src/jobs.cpp`; the multi-rate comparison changes the data rate only from `loop()` via
  `compareDue()`/`compareStep()`, never during sample processing.
- After anything that pauses sample flow (mailbox job, flash write, rate change) call `sampleTimeoutRestart()` so no
  false DRDY timeout is reported.
- **Watchdog** (`src/watchdog.*`): hardware watchdog (8 s) fed from `loop()` only while core 1's heartbeat
  (`watchdogHeartbeat()` in `loop1()`) keeps changing; a core-1 stall > 1 s triggers `drive::emergencyStop()` and an
  immediate reboot. Any new code where core 0 intentionally waits on core 1, or where core 1 is paused (flash writes),
  must call `watchdogHold()`. Nothing on core 0 may block longer than 8 s, nothing in `loop1()` longer than 1 s.
- **WLAN setup** (`src/web/wifi_manager.*`, `wifi_web.cpp`, page `pages/wifi.h`): credentials in `/wlan.bin`
  (`WifiCredentials`, 128 B, `"WLN1"`, saved immediately via `saveWifiCredentials()` in `settings.cpp`). Without
  credentials, after 2 min without connection since boot/change, with START+STOPP held at boot, or `wifi hotspot`,
  an open AP `OpenSmartPress-XXXX` + `DNSServer` runs (AP_STA). A request hook (`server.addHook`) redirects every
  hotspot request except `/wifi*`, `/style.css`, `/language.js` to `/wifi`. arduino-pico's `WiFi.beginNoBlock()`
  actually blocks until the join finishes: timeout is set to 3 s, attempts never run while `drive::busy()`
  and, with the AP open, only without AP clients. Call `WiFi.mode(WIFI_AP_STA)` before `begin` while the AP runs
  (in mode `WIFI_AP` arduino-pico would restart the AP with the STA SSID). `wifi ...` commands are dispatched in
  `processCommand()` before lowercasing (SSID/password are case-sensitive).
- Web pages are C++ raw string literals in `src/web/pages/` (edit those), but the firmware serves gzip copies from
  `src/web/pages/gz/` generated by `python tools/pack_pages.py` — run it after every page change; CI checks
  them with `--check` (decompress + compare). `webSendPage()` sends a page in 2 KB pieces with
  `webBackground()` in between, so pages load even during a press (there is no wait page anymore). The browser polls `GET /data?p=&l=` (JSON built with
  `jsonf` in `src/web/webserver.cpp`) and converts counts → grams/µV itself from `cfg`. No authentication, but every
  state-changing route must be POST and start with `if (!webWriteAllowed()) return;` (requires header
  `X-OpenSmartPress: 1` — CSRF protection); the page JS sends that header on every POST.

### Persistent settings (`src/settings.*`)
- Stored in LittleFS as `/einst.bin` (128 bytes, the three blocks back to back). Save = write `/einst.neu`, read it
  back, `LittleFS.rename()` onto `/einst.bin` (atomic). Load checks each block: file, else the old EEPROM emulation
  (older firmware; also the save target if LittleFS is unavailable), else defaults. Hence `batchesStart()` runs
  before `settingsStart()` in `setup()`.
- `Settings` (EEPROM address 0, `static_assert` 32 bytes, magic `"WLZ1"`), `MotorSettings` (64, 64 bytes, `"MOT1"`),
  `PressSettings` (128, 32 bytes, `"PRS1"`), each with CRC-32.
- Changing a layout: keep the asserted size (use reserve bytes) or bump the version — a mismatch silently falls
  back to defaults on load. Saved only on `s` (refused while the motor runs, like all flash writes).

### Data formats
USB binary frame (`m 4`): 8 bytes `A5 5A | seq u16 LE | counts i24 LE | CRC-8 (poly 0x07, init 0) over bytes 2–6`,
built by `binaryFrame()` in `src/frame.h` (tested in `tests/host`). CSV (`m 2`): `seq,t_us,raw`.
`src/frame.h`/`src/usb_output.cpp` and the README's data format section must change together.
`PressHeader` field offsets read by the press page are pinned with `static_assert(offsetof…)` in `src/batches.h`.
