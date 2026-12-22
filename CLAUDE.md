# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Project

**Target:** Raspberry Pi Pico 2 W (RP2350, ARM) only — the Pico W / RP2040 version is discontinued. No RP2040 `#if`
guards; `src/konfig.h` stops the build (`#error`) for any other board or RISC-V. Open items (hardware checks, encoder
wiring) are in `TODO.md` — nothing has been verified on a Pico 2 W yet.

Firmware for a Raspberry Pi Pico 2 W (RP2350) that reads a 50 kg load cell through an ADS1256 24-bit ADC, drives a
Nema-23 closed-loop stepper (HB808C driver), and runs a production press process: every press is recorded as a
force-over-path curve with statistics, stored in sessions on the Pico's flash, and shown/exported via a web UI over WLAN.
`README.md` is the authoritative user documentation (wiring, commands, data formats, file layout); keep it in sync when
commands, pins, HTTP endpoints, the USB protocol or the file structure change. The hardware/wiring sections describe
the control board (`pcb/`): connections are given per terminal (J1 supply, J2 HB808C, J3 load cell, J4 buttons,
J5 extension) — keep them in sync with `pcb/werkzeug/entwurf.py`. On the board, PUL/DIR/ENA are low-side AO3400A
MOSFETs driven by the GPIO (pin high = optocoupler on → `mp inv 0`). New commands also go into
`zeigeHilfe()` in `src/befehle.cpp` and the command tables in `help.md`/`help.de.md` (user help, linked from the web UI's
"Hilfe" button via GitHub; there is no help page on the Pico anymore).

**Bilingual docs and UI:** `README.md`, `help.md` and `docs/hardware.md` are English (the default on GitHub);
`README.de.md`, `help.de.md` and `docs/hardware.de.md` are the German versions — every change to one must be made to
the other (same structure; the web UI's "Hilfe" buttons link `help.de.md` by default and `help.md` via `data-href-en`,
e.g. `help.de.md#pressen` / `help.md#pressing`, so keep those anchors). The web UI is written
in German; `src/web/seiten/sprache.h` (served as `/sprache.js`) translates it in the browser (DE/EN switch,
localStorage `wz_sprache`): static text/`title`/`placeholder` via the `WOERTER` dictionary (key = German text with
collapsed whitespace), strings built in JS via `T("… {0} …", v)`, firmware strings (`zustandText`, `stoppText`,
`presseBereit` reasons) via `TF()`; numbers/dates via `LOC()`, never a hard-coded `"de-DE"`. New UI text needs a
`WOERTER` entry (must stay valid JSON); `python tools/sprache_pruefen.py` (run in CI) reports missing ones. New
firmware texts shown in the UI go into `WOERTER` (and `DE_TEXT` for umlauts) by hand. Don't name a local variable
`T`, `TF`, `LOC` or `SPR` in page scripts. Serial/log messages, commands and `/sitzung/export` stay German.

**Hardware data:** datasheet values of the parts (load cell accuracy, overload limits, excitation range, …) and what
they mean for this setup are in `docs/hardware.md`. Read it before changing limits in `src/konfig.h`, force
thresholds or accuracy claims; add new parts' datasheets there.

**Language:** All identifiers, comments, serial messages and the primary docs are German. Write new code, comments and
UI text in German in the same style (e.g. `Einstellungen`, `verarbeiteBefehl`, `Auftrag`), then add the English
translation (see "Bilingual docs and UI" above).

## Build / run

- Arduino sketch; the folder must be named `OpenSmartPress`. All code except `setup/loop/setup1/loop1` lives in `src/`,
  which Arduino compiles recursively. The `.ino` includes headers as `"src/..."`; files inside `src/` include each other
  with relative paths (`"../adc.h"` from `src/web/`).
- Core: "Raspberry Pi Pico/RP2040/RP2350" by Earle Philhower **6.4.0**, board "Raspberry Pi Pico 2W", CPU
  Architecture **"ARM"**, Flash Size **"4MB (Sketch: 2MB, FS: 2MB)"** (LittleFS holds the sessions; the EEPROM sector
  is the same in every partition option). No extra libraries.
- `wlan_zugang.h` (git-ignored, sketch root) is optional (`__has_include`): development defaults used while no
  `/wlan.bin` exists. Only `src/web/wlan.cpp` includes it; CI builds without it (product configuration).
- Compile check (arduino-cli is installed at `~/bin/arduino-cli`, core already installed):
  ```
  ~/bin/arduino-cli compile --fqbn rp2040:rp2040:rpipico2w:arch=arm,flash=4194304_2097152 --warnings all --build-path build .
  python tools/ram_pruefen.py build
  ```
  Must build without compiler warnings. Reference size: ~640 KB of 2 MB flash, ~406 KB of 512 KB static RAM (~118 KB
  left for heap/stack — the IDE's "low memory" notice above 75 % is expected; `roh[ROH_N]` is 128 KB, the press
  recording ring `proben[PROBEN_N]` 96 KB; CI fails above 410 000 bytes; `wd` shows both cores' stack
  high-water marks). `tools/ram_pruefen.py` disassembles the build and fails if any `.time_critical` function of the
  sketch (or anything it calls) branches into flash or a veneer. Upload: same FQBN with `upload -p COMx` (or the
  Arduino IDE).
- Host tests: `sh tests/host/run.sh` (g++; on this Windows machine `wsl -e sh tests/host/run.sh`). They cover the
  Arduino-free headers `pruefsumme.*`, `rahmen.h`, `welford.h`, `treiber/SensorWaechter.h`,
  `treiber/AnschlagWaechter.h`, `treiber/LastFilter.h`, `archiv.h`, `jsonlesen.h`,
  `nullpunkt.h` — keep those free of
  `<Arduino.h>` and put new pure logic there with a test. `.github/workflows/firmware.yml` runs the tests and the
  compile check (no warnings, RAM limit, `ram_pruefen.py`). Everything else is verified on hardware via the serial monitor (newline
  line ending; `h` = help, `i` = status) or the web UI at `http://opensmartpress.local/`.
- **Releases:** a tag `v*` makes `.github/workflows/firmware.yml` write `fw_version.h` (git-ignored, sketch root,
  read by `src/version.h`: `FW_VERSION`, else `"dev"`; CI commits get `dev-<sha7>`) and publish
  `waegezelle-<tag>-pico2w.uf2` + `.sha256` as a GitHub release (hyphen in the tag = pre-release). The version goes
  out in the boot banner, `i`, `#CFG fw=/fw_datum=`, `/presse/status` (`fw`, `fwd`), MCP `geraet_status` and
  `serverInfo.version`. Flashing a UF2 keeps LittleFS as long as the flash layout stays the same.
- **Companion** (`begleiter/`, README.md/README.de.md): smartphone PWA for the range, built by
  `python tools/begleiter_bauen.py` from `presse.h`/`webstil.h`/`sprache.h` into `begleiter/dist/` (git-ignored,
  CI publishes `main` via GitHub Pages). `weiche.js` answers the page's Pico routes from IndexedDB – a new route the
  press page fetches needs an answer there; device-only cards are hidden by id in `begleiter.css`; companion texts
  (`leiste.html`, `tx("…")` in `weiche.js`) are checked by `sprache_pruefen.py`. Return path =
  `los_NNNN_zusatz.json`, merged three-way by "Zusatzdaten importieren …" (`zZusammenfuehren()` in `presse.h`, batch
  found via `/sitzungen` `et`). Keep the file format in both READMEs in sync.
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
(`ADS_TAKT_HZ` in `src/konfig.h`, 7680000 for the old module): rate names ("Stufe", DRATE table) stay the 7.68 MHz
values, `ads.sampleRate()` returns the actual rate (× fCLKIN/7.68 MHz), `ads.stufe()` the name; `#CFG`/`/daten` carry both.

## Architecture

### Dual-core split (the central design constraint)
- **Core 1** (`setup1`/`loop1` in the `.ino`) owns all ADS1256 access and the motor: `loop1()` calls
  `antrieb::schritt()` and `adcKern1Schritt()`. The DRDY ISR must be attached from core 1, which is why
  `startContinuous()` runs inside the core-1 mailbox handler.
- **Core 0** (`setup`/`loop`) does processing, USB, WLAN and the web server. WLAN code may only run on core 0
  (arduino-pico without FreeRTOS).
- **Core 0 → core 1 ADC jobs** (`src/adc.cpp`): single-slot mailbox (`volatile adcOp` + `__dmb()` barriers); core 0
  busy-waits in the private `adcAusfuehren()`. Public wrappers: `initADS`, `setzeRate`, `adcSelbstkalibrierung`,
  `adcRegisterLesen`. Never call `ads.*` configuration methods from core 0; add a new `OP_*` and wrapper in `adc.cpp`.
- **Core 1 → core 0 samples** flow through the driver's ring buffer (4096 entries, sequence number + timestamp; gaps
  are counted as lost samples). `messwerteAbholen()` (`src/verarbeitung.cpp`) drains it and runs the per-sample
  pipeline: filter → overload/clip monitoring → web live data → running job → USB output.
- **Motor**: `src/treiber/Antrieb.*` runs on core 1; core 0 only uses `sende()`, `stopp()`, `status()`,
  `ereignisHolen()`, `beschaeftigt()`. `src/motor.cpp` converts force limits from grams to counts (tare/factor) and
  sends them in `antrieb::Param` with every command. `antrieb::messwertIsr()` is the ADS1256 DRDY callback, so a
  downward move stops within one step on contact/max force — keep that path short and allocation-free.
- **Interrupt code lives in RAM** (`__not_in_flash_func`): `ADS1256::isrRoh/isrLesen` (raw GPIO handler via
  `gpio_add_raw_irq_handler`, SPI read via registers — not `attachInterrupt`/`SPI.transfer`), `antrieb::messwertIsr`,
  `pwmIsr`, `anhalten`. The flash cache is shared with core 0 (WLAN). Anything new called from these paths must be
  inline or RAM-placed too (`tools/ram_pruefen.py` checks for branches into flash veneers). Watch out: SDK inlines
  that branch on the RP2350's 48 GPIOs (e.g. `gpio_get`) get outlined into flash with `-Os` — read `sio_hw->gpio_in`
  directly (`pinPegel()` in `ADS1256.cpp`). The Cortex-M33 has hardware divide and a single-precision FPU, but keep
  float math to the simulation path (FPU context stacking adds ISR latency) and 64-bit division (library call) to
  the lost-sample path.
- **RP2350 erratum E9:** internal pull-downs can latch an input at ~2 V — don't use `gpio_pull_down`/`INPUT_PULLDOWN`;
  use pull-ups or an external pull-down ≤ 8.2 kΩ (details in `docs/hardware.md`).
- **Sensor fault** (`treiber/SensorWaechter.h`, checked in `messwertIsr()` on the raw counts): clipped (same limit as
  `ADS1256::CLIP_GRENZE`, `static_assert` in `adc.cpp`) or 64 identical raw values → `Stopp::SENSOR` stops every
  downward move and `starten()` refuses new ones; upward moves stay allowed. Not checked in simulation. Core 1
  reports changes as `EreignisTyp::SENSOR` from `loop1` (never call `melde()` from an ISR — one producer context).

- **Tare/factor changes** must reach core 1: send `BefehlTyp::PARAM` after changing `cfg.tara`/`cfg.faktor`.
  `parameterUebernehmen()` converts the load filters (`treiber/LastFilter.h`) to the new tare, because the contact search
  takes its reference from them right away.

### Press process and sessions
- **Core 1** (`Antrieb.cpp`, `BefehlTyp::PRESSEN`): states `PR_ANFAHRT` (rapid to `presseAnfahrt`) → `PR_DRUECKEN`
  (`vPressMmS` to `presseEnde` = `mot.kalEnde`, max force ends early) → `PR_HALTEN` → `PR_ZURUECK`; events
  `PRESSE_FERTIG`/`PRESSE_FEHLER`. Compliance compensation (`mp nachg` µm/N in `Einstellungen::nachg1000`, 0 = off):
  core 0 sends `Param::ausgleich*`/`block*`/`presseEndeMax` (`ausgleichSetzen()` in `motor.cpp`); `messwertIsr()` stops
  `PR_DRUECKEN` where `pos − (last − kalKraft) × compliance ≥ presseEnde` (`Stopp::ZIEL`) or on a frame-steep force
  rise before it (`Stopp::ANSCHLAG`, `treiber/AnschlagWaechter.h`: 0.02 mm window within 0.1 mm, 0.08 mm window within
  0.5 mm; at the stop the compensated target recedes as fast as the motor moves, so without it only max force ends the
  move). The recording range runs to `motorPresseEndeMax()`. During pressing/holding `messwertIsr()` pushes `{t, pos, load counts, phase}` into an
  SPSC ring (`aufzeichnungHolen()`), so force and position come from the same ISR.
- **Core 0** (`src/presse.cpp`): start checks (`presseBereit()` — includes "stroke calibrated this power cycle",
  `motorEndpunktAktuell()`), bins samples into ≤ `PRESSE_PUNKTE_MAX` path segments, computes per-press statistics
  exactly from all samples, saves after the return stroke. Path = mm relative to the tool endpoint (position 0).
- **Storage** (`src/sitzungen.cpp`, LittleFS): `/s/<id>/meta.bin`, `index.bin` (all `PressKopf`s), `pNNNN.bin`
  (`PressKopf` 128 B + `PressPunkt` 4 B each, ≤ 1984 points = 8064 B ≤ two flash blocks, `static_assert`). The browser parses these with `DataView`
  (`src/web/seiten/presse.h`): changing `PressKopf` means updating the JS offsets and `PRESS_VERSION`.
  A deleted press (`sitzungPresseLoeschen`, `sit pl`, `POST /sitzung a=presse_loeschen`) stays in `index.bin` as a
  tombstone (`status = PRESS_GELOESCHT`, `punkte = 0`) and its `pNNNN.bin` is removed: index entry i stays press
  i+1 and numbers are never reused (new nr = entries + 1). Page, export and session counts skip tombstones.
  `zusatz.json` (≤ `SITZUNG_ZUSATZ_MAX` 16 KB, `GET/POST /sitzung/zusatz`, `sitzungZusatzSchreiben()` atomic via
  `zusatz.neu`) is owned by the press page: load data, sorting limits, next case number, per press nr
  `{h case, v MV [m/s], c CBTO, f flyer, b remark}`, range data `stand` (companion). The Pico only checks the `{ }` frame and embeds it as
  `sitzung.zusatz` in the JSON export; the body arrives as arg `plain` and sits in the heap twice, hence the cap.
- **Batch archive** (`.wza`, `src/archiv.h`): `GET /sitzung/archiv?id=` streams every file of `/s/<id>/` unchanged
  (header + name/size/content/CRC-32 per file), `POST /sitzung/import` takes it as a raw body (`webImportDaten()`, the
  WebServer's raw handler, `hintergrund()` per chunk) and `ArchivLeser` feeds `ImportZiel` in `sitzungen.cpp`: new
  folder with marker `import.lauf`, `meta.bin` (with the new number; the old one if free) written last, anything
  half-done removed (also at boot). New files in a session folder must be accepted in `ImportZiel::beginn()`.
- **Reloading analysis** (all in the press page): mean plateau force (default sorting value), compression (rise above
  the extended plateau line), hold relaxation, frame compliance; class A/B/reject around median or target (`SI`,
  `klasse()`), histogram, strings, Cpk, chronograph CSV import, value ↔ MV correlation, session comparison (Welch t /
  F test via `betai()`). Kennwerte for MV/CBTO read the global `Z`; `mitZusatz()` swaps it for the comparison session.
- **Flash writes pause core 1** (ADC ISR, step counting). All writes go through `sitzungen.cpp`, which refuses while
  `antrieb::beschaeftigt()`, and call `watchdogWarten()` + `messTimeoutNeustart()` afterwards.
- Web UI layout: `/` (also `/presse`) is the main page `presse.h` with three hash views (`#setzen`, `#auswertung`,
  `#einstellungen`; plus `#stand` = range view, only with `body.begleiter` in the companion, class `nurBegl`; `hashAnwenden()` opens the view containing any other anchor), `/einrichtung` is `einrichtung.h`
  (setup assistant, see below), `/geraet` is `webui.h` (scale & drive, developer mode only), `/wlan` is
  `wlan_seite.h`. The UI uses
  reloading terms (press = Patrone, session = Los, tool = Matrize, plateau force = Halsdruck, insertion peak =
  Losbrechkraft, manufacturer lot = Charge); commands, log, firmware texts and formats keep the technical names
  (firmware reasons are mapped for display in `DE_TEXT`). Colour scheme: `wz_thema` = "" (system) / "hell" / "dunkel",
  tokens in `webstil.h` (light values exist twice: `[data-thema="hell"]` and the `prefers-color-scheme` block; canvas
  code reads `--akzent`, `--ar`, `--wr`, `--fr`, `--hell` etc., keep those names). Charts in a hidden view are skipped
  (`sichtbar()`).
- **First start-up and developer mode:** `Einstellungen::einrichtung` (former reserve byte) holds `EINR_ANTRIEB_GEPRUEFT`
  (direction and steps/mm confirmed, `einr antrieb ok`; without it `mot kal` and `presseBereit()` refuse unless
  simulating; `mp spmm/dir/inv` with a new value clears it) and `EINR_FERTIG` (`einr fertig`); both go out as `einr`
  in `/daten` (`cfg`) and `/presse/status`. The main page redirects to `/einrichtung` while `EINR_FERTIG` is missing
  (not in developer mode, not after "Später", sessionStorage `wz_einr_spaeter`). The assistant (safety → WLAN →
  scale → drive `mp` → direction/travel check → `mot kal` → `einr fertig`) gates every move behind a checklist.
  Developer mode = localStorage `wz_entwickler`: elements with class `nurEntw` (simulation, log/command line, link to
  `/geraet`) are hidden without it, and `webui.h` redirects to `/#bEntwickler`. Keep safety-relevant checks in the
  firmware; the page only guides.
- Web: main page routes in `src/web/presse_web.cpp` (status, sessions, binary curves, CSV/JSON export). Long
  responses call `hintergrund()` = `webHintergrund()` (feed watchdog, drain ADC samples, `presseSchritt()`). JSON helpers `jsonStart/jsonf/jsonEnde` live in
  `webserver.cpp`. The START button (GP6) starts a press; calibration only via web/`mot kal`.
- **MCP for AI agents** (`src/web/mcp_web.cpp`, `POST /mcp`): stateless MCP "Streamable HTTP" (JSON-RPC 2.0, plain
  `application/json` answers, no SSE; `GET` → 405), requests parsed with `jsonlesen.h` (no heap, no recursion).
  Tools are **read-only by design** (no moving, pressing, settings, deleting) — that is why `/mcp` is the one POST
  route without `webSchreibenErlaubt()`; it checks `Origin` instead (DNS rebinding: only IP, `localhost`, `*.local`).
  A tool writes its JSON with `jsonf` between `werkzeugStart()`/`werkzeugEnde()`, which switch on `jsonMaskierung()`
  so the JSON becomes the escaped `text` of the result; inner strings via `textInhalt()` (keeps valid UTF-8).
  `los_uebersicht`/`pressung_kurve` refuse while the drive moves (like the export). `messkette_diagnose` reads the
  live statistic, the last `n`/`nv` results (`letzteRauschanalyse`, `letzterRauschvergleich` in `auftraege.cpp`),
  the zero-point ring (`nullpunkt.h`, fed per sample in `verarbeiteMesswert()` while the drive is idle and no job
  runs: 240 × 2 min, 2.9 KB RAM) and the stiffness: preferably `/steif.json` (last stiffness check, written by
  `webui.h` via `POST /steifigkeit` after every completed check, `steifigkeitSchreiben()` in `sitzungen.cpp`, layout
  in the README – keep `sfPicoSpeichern()`, `steifigkeitSenden()` and the README in sync), else the stroke
  calibration only with ≥ 0.05 mm / 20 N beyond the contact. Tool names/fields are German and listed in
  `WERKZEUGE` (must stay valid JSON, `python tools/mcp_pruefen.py` in CI); the datasheet values in `geraet_konfiguration` mirror `docs/hardware.md`.
  New tools go into `WERKZEUGE`, `WERKZEUG_LISTE` and the MCP section of both READMEs.
- **Simulation** (`sim an`, RAM only): `Param::simulation` makes `messwertIsr()` replace the measured load with a
  model (`simLast()` in `Antrieb.cpp`: virtual tool + per-press workpiece, peak force range, noise, crack rate,
  insertion peak). Model parameters live in `SimEinst` (`motor.cpp`, RAM only, `sim <name> <wert>`), go to core 1 in
  `Param::sim*`, are reported as `simp` in `/presse/status`, and the press page's "Parameter …" dialog remembers them
  in localStorage and re-sends them on `sim an`. Step pulses still
  run, so the whole state machine is exercised without a motor; the ADC still clocks the samples. Saved presses carry
  `PressKopf::simuliert`. New `antrieb::Stopp` values go at the end and into `GRUND` in `presse.h` (stored as
  `PressKopf::endGrund`).
- **Raw press data for the browser**: `probeVerarbeiten()` also packs every sample into `roh[ROH_N]` (`RohProbe`,
  8 B: t in 4 µs, load int24, position 23 bit + hold bit; 128 KB). `GET /presse/roh` serves it (48-byte header, see
  `presse_web.cpp`); `presse.h` (web page) polls it during a press, stores raw samples + a per-step curve in IndexedDB
  and prefers that curve when `n === PressKopf::proben`. Analysis smooths raw curves to the Pico segment width so
  statistics stay comparable. Format changes must be made in `presse.cpp`, `presse_web.cpp` and the page together.
- Settings block `PresseEinst` (third block of `/einst.bin`): `anfahrt`, `vpress`, `halt`, `vanfahrt`, `vrueck` via `mp`.
  `anfahrt` is capped to `PRESSWEG_MAX_MM` (45 mm = largest stroke, default `PRESSWEG_STANDARD_MM` 5 mm, `konfig.h`;
  values are clamped on load); the ≤ 1984 Pico curve points spread over this path, so it should be set tightly.
  `mp kalrueck` (`MotorEinst::kalRueck100`) sets where core 1 stops after stroke calibration: that many mm above the
  contact, at most `hubMm` (may be above the calibration start), 0 = back to the start position.

### Module conventions
- Module state is `static` inside its `.cpp`; other modules use functions. Exceptions (shared via `extern`): `ads`,
  `adsOk` (adc), `cfg`, `mot`, `pres` (einstellungen), `meld`/`webLog` (meldung), `wlanAn` (wlan), and the read-only web data
  in `src/web/livedaten.h`.
- Pins and hardware limits live only in `src/konfig.h`.
- All user-facing text goes through `meld` (`Meldung : Print`), which writes to USB **and** the web log ring buffer.
  Messages start with `#` so they can be interleaved with binary/CSV frames. `sendeCfg()` emits the machine-readable
  `#CFG k=v …` line (documented in the README) — keep its keys stable.
- Long operations (tare, calibration, noise analysis, multi-rate comparison `nv`) are non-blocking jobs in
  `src/auftraege.cpp`; the multi-rate comparison changes the data rate only from `loop()` via
  `vergleichFaellig()`/`vergleichSchritt()`, never during sample processing.
- After anything that pauses sample flow (mailbox job, flash write, rate change) call `messTimeoutNeustart()` so no
  false DRDY timeout is reported.
- **Watchdog** (`src/watchdog.*`): hardware watchdog (8 s) fed from `loop()` only while core 1's heartbeat
  (`watchdogHerzschlag()` in `loop1()`) keeps changing; a core-1 stall > 1 s triggers `antrieb::notHalt()` and an
  immediate reboot. Any new code where core 0 intentionally waits on core 1, or where core 1 is paused (flash writes),
  must call `watchdogWarten()`. Nothing on core 0 may block longer than 8 s, nothing in `loop1()` longer than 1 s.
- **WLAN setup** (`src/web/wlan.*`, `wlan_web.cpp`, page `seiten/wlan_seite.h`): credentials in `/wlan.bin`
  (`WlanZugang`, 128 B, `"WLN1"`, saved immediately via `wlanZugangSpeichern()` in `einstellungen.cpp`). Without
  credentials, after 2 min without connection since boot/change, with START+STOPP held at boot, or `wlan hotspot`,
  an open AP `OpenSmartPress-XXXX` + `DNSServer` runs (AP_STA). A request hook (`server.addHook`) redirects every
  hotspot request except `/wlan*`, `/stil.css`, `/sprache.js` to `/wlan`. arduino-pico's `WiFi.beginNoBlock()`
  actually blocks until the join finishes: timeout is set to 3 s, attempts never run while `antrieb::beschaeftigt()`
  and, with the AP open, only without AP clients. Call `WiFi.mode(WIFI_AP_STA)` before `begin` while the AP runs
  (in mode `WIFI_AP` arduino-pico would restart the AP with the STA SSID). `wlan ...` commands are dispatched in
  `verarbeiteBefehl()` before lowercasing (SSID/password are case-sensitive).
- Web pages are C++ raw string literals in `src/web/seiten/` (edit those), but the firmware serves gzip copies from
  `src/web/seiten/gz/` generated by `python tools/seiten_packen.py` — run it after every page change; CI checks
  them with `--pruefen` (decompress + compare). `webSeiteSenden()` sends a page in 2 KB pieces with
  `webHintergrund()` in between, so pages load even during a press (there is no wait page anymore). The browser polls `GET /daten?p=&l=` (JSON built with
  `jsonf` in `src/web/webserver.cpp`) and converts counts → grams/µV itself from `cfg`. No authentication, but every
  state-changing route must be POST and start with `if (!webSchreibenErlaubt()) return;` (requires header
  `X-Waegezelle: 1` — CSRF protection); the page JS sends that header on every POST.

### Persistent settings (`src/einstellungen.*`)
- Stored in LittleFS as `/einst.bin` (128 bytes, the three blocks back to back). Save = write `/einst.neu`, read it
  back, `LittleFS.rename()` onto `/einst.bin` (atomic). Load checks each block: file, else the old EEPROM emulation
  (older firmware; also the save target if LittleFS is unavailable), else defaults. Hence `sitzungenStarten()` runs
  before `einstellungenStarten()` in `setup()`.
- `Einstellungen` (EEPROM address 0, `static_assert` 32 bytes, magic `"WLZ1"`), `MotorEinst` (64, 64 bytes, `"MOT1"`),
  `PresseEinst` (128, 32 bytes, `"PRS1"`), each with CRC-32.
- Changing a layout: keep the asserted size (use reserve bytes) or bump the version — a mismatch silently falls
  back to defaults on load. Saved only on `s` (refused while the motor runs, like all flash writes).

### Data formats
USB binary frame (`m 4`): 8 bytes `A5 5A | seq u16 LE | counts i24 LE | CRC-8 (poly 0x07, init 0) over bytes 2–6`,
built by `binaerRahmen()` in `src/rahmen.h` (tested in `tests/host`). CSV (`m 2`): `seq,t_us,roh`.
`src/rahmen.h`/`src/usb_ausgabe.cpp` and the README's data format section must change together.
`PressKopf` field offsets read by the press page are pinned with `static_assert(offsetof…)` in `src/sitzungen.h`.
