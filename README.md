# OpenSmartPress

![OpenSmartPress: press with stepper motor and load cell next to a laptop showing the web UI with seating curves](docs/osp.jpeg)

**Try it in the browser:** [companion app](https://eggce.github.io/OpenSmartPress/) – the press page without a Pico, opens with an example batch ([details](companion/README.md))

**English** · [Deutsch](README.de.md)

Precise force and weight measurement with a 50 kg load cell, a 24-bit **ADS1256** ADC and a
**Raspberry Pi Pico 2 W**. Readings appear live in the browser over WLAN; USB serves only for setup and diagnostics (serial monitor).
Data rates from 2.5 to 30 000 samples per second can be switched during operation.

> The firmware only runs on the **Raspberry Pi Pico 2 W (RP2350)**.

> Status: firmware and web interface are in use on the control board (`pcb/`, v1.0). Settings and limits are
> tailored to the setup described below.

**Video:** OpenSmartPress in action (click the image to open YouTube)

[![OpenSmartPress on YouTube](https://img.youtube.com/vi/wHO0QPex5B8/hqdefault.jpg)](https://www.youtube.com/watch?v=wHO0QPex5B8)

## Contents

- [Features](#features)
- [Hardware](#hardware)
  - [Connectors](#connectors)
  - [Drive](#drive)
- [Software setup](#software-setup)
  - [Flashing the firmware (UF2)](#flashing-the-firmware-uf2)
- [Operation](#operation)
  - [Web interface](#web-interface)
  - [First start-up (setup assistant)](#first-start-up-setup-assistant)
  - [WLAN setup](#wlan-setup)
  - [First steps over USB (without the assistant)](#first-steps-over-usb-without-the-assistant)
  - [Commands](#commands)
  - [Setting up the drive and calibrating the end point](#setting-up-the-drive-and-calibrating-the-end-point)
  - [Pressing (production)](#pressing-production)
  - [Stiffness check up to 20 kg](#stiffness-check-up-to-20-kg)
  - [AI agents (MCP)](#ai-agents-mcp)
- [Example measurement: noise by data rate](#example-measurement-noise-by-data-rate)
- [Software structure](#software-structure)
  - [Data formats](#data-formats)
- [Notes](#notes)
- [Licence](#licence)

## Features

- **Continuous ADS1256 operation** (RDATAC) with a DRDY interrupt on a dedicated processor core, SPI at 1.9 MHz,
  ring buffer for 4096 samples. Lost samples are counted and displayed.
- **Web interface** served directly by the Pico: weight display, live time/weight chart with min/max band,
  live statistics, log and command line, in **German or English** (switch DE/EN). Explanations and tuning tips are
  in [help.md](help.md).
- **Setup assistant** for the first start-up: safety notes, WLAN, scale calibration, drive setup, direction and
  travel check, stroke calibration. Operators get a simple seating interface; diagnostics and the command line only
  appear in developer mode.
- **Smoothing** as a moving average over a freely selectable time (0–60 s), independent of the data rate.
- **Tare and calibration** with plausibility check (sensitivity in mV/V, uncertainty of the factor).
- **Noise analysis**: standard deviation in counts, µV and grams, effective and noise-free resolution,
  scatter after averaging to 10 SPS. `nv` compares several data rates automatically.
- **Monitoring**: warning from 100 % rated load, alarm from 120 % (LED), detection of a clipped ADC.
  A sensor fault (reading at the limit or frozen) stops and blocks every downward move.
- **MCP interface for AI agents** (`POST /mcp`, read-only): any agent on the local network can query status,
  technical configuration, measuring-chain diagnostics (noise, zero drift, stiffness) and all batches and press
  curves, and evaluate them further. See [AI agents (MCP)](#ai-agents-mcp).
- Settings (tare, factor, smoothing, data rate, drive) are stored in flash, safe against power loss,
  in the file `/einst.bin` (LittleFS).

## Hardware

The electronics sit on the **control board** in [`pcb/`](pcb/README.md) (KiCad 10, assembled by JLCPCB): the Pico
plugs into sockets, everything else is soldered on. Load cell, driver, push-buttons and supply connect to its
terminals. Status: v1.0, built and in use – fabrication files, part choices and bring-up steps are in
[pcb/README.md](pcb/README.md).

| Part | Type / value |
|---|---|
| Microcontroller | Raspberry Pi Pico 2 WH (RP2350, ARM cores, 4 MB flash; with pin headers), plugged into J6/J7 |
| ADC | ADS1256 on the board, 8 MHz crystal, REF5025 reference (2.5 V), PGA 64 |
| Bridge excitation | 5.00 V from an LT3042 (low-noise linear regulator) on the board |
| Supply | 24 V DC (the HB808C's power supply), on the board 24 V → 6.5 V (switching regulator) → 5 V |
| Load cell | 50 kg, flat diaphragm, 350 Ω full bridge, 1.0–2.0 mV/V |
| Drive | Nema 23 closed-loop stepper motor with **HB808C** driver, ball screw, stroke 45 mm |
| Frame | 3D-printed, one piece: files, print settings and assembly in [3dprint/README.md](3dprint/README.md) |

Datasheet values of the parts and what they mean for this setup: [docs/hardware.md](docs/hardware.md).

### Connectors

Board v1.0: all terminals are pluggable 3.81 mm screw terminals (the plugs are ordered loose). Board v1.1 (draft, untested – do not order): fixed
5.0 mm screw terminals (KF301, wires 0.5–1.5 mm² / AWG 22–14; crimp ferrules onto thinner load cell wires), soldered
by JLCPCB – J2 consists of three blocks (J21–J23), J3 of two (J31/J32); pin numbers and signal names are printed on
the board. Pin numbering and assignment are the same on both versions. Details: [pcb/README.md](pcb/README.md).
Pin 1 is marked on the board.

**J1 – supply:** barrel jack 5.5 × 2.1 mm, **centre = +24 V**, 30 V / 3 A. Protected by a PTC fuse (0.5 A), reverse
polarity diode and TVS diode. The board draws well under 100 mA.

**J2 – HB808C driver** (common anode: the board supplies 5 V to PUL+/DIR+/ENA+ and switches PUL−/DIR−/ENA− to GND
with MOSFETs):

| J2 | Signal | HB808C | Pico |
|---|---|---|---|
| 1 | +5 V | PUL+ | |
| 2 | PUL (switched to GND) | PUL− | GP2 |
| 3 | +5 V | DIR+ | |
| 4 | DIR (switched to GND) | DIR− | GP3 |
| 5 | +5 V | ENA+ | |
| 6 | ENA (switched to GND) | ENA− | GP4 |
| 7 | ALM (10 kΩ pull-up to 3.3 V, 1 kΩ series) | ALM+ | GP5 |
| 8 | GND | ALM− | |

A high pin turns the driver's optocoupler on: set **`mp inv 0`** (default). ENA is recommended (`mp ena 1`: opto
on = motor off), ALM is optional (`mp alm 1` or `2`).

**J3 – load cell:**

| J3 | Signal | Wire (usual colour) |
|---|---|---|
| 1 | +5.00 V excitation (LT3042) | red (EXC+) |
| 2 | GND | black (EXC−) |
| 3 | signal + → AIN0 | green (SIG+) |
| 4 | signal − → AIN1 | white (SIG−) |
| 5 | GND | shield |

Differential measurement AIN0–AIN1 behind an RC filter (100 Ω, 10 nF differential, 1 nF to GND), input buffer on,
PGA 64: range ±78.125 mV, 1 count = 9.313 nV. If the reading falls when the cell is loaded, swap green and white.

**J4 – push-buttons** (normally open, to GND; each with 10 kΩ pull-up, 1 kΩ series resistor and 100 nF on the board):

| J4 | Signal | Pico | Function |
|---|---|---|---|
| 1 | START | GP6 | starts a press (when everything is ready) |
| 2 | STOP | GP7 | stops immediately (software, **not** an emergency stop) |
| 3 | GND | | common return |

Holding START and STOP at power-on opens the WLAN setup hotspot.

**J5 – extension** (pin header 2.54 mm): 1 = 3.3 V, 2 = GP10, 3 = GP11, 4 = GP26, 5 = GP27, 6 = GND. GP10/GP11
are the inputs of the encoder test `enc` (encoder EA+ / EB+, each via a 10 kΩ / 20 kΩ divider to GND, because the
encoder outputs 5 V; GND to EGND; disconnect after the test). GP26/GP27 are free.

**USB** on the Pico: firmware upload and serial monitor. Not needed in production.

**LEDs** (board v1.1, draft, untested): blue = 5 V and 5VA (analog supply) present. Five purple status LEDs to the right of the Pico,
active low (anode at 5 V, cathode via 1 kΩ to the pin): PRESSE (GP14), SENSOR (GP13), ALARM (GP12), MOTOR (GP9),
WLAN (GP8). The firmware does not drive them yet (planned, see `TODO.md`); until then they stay off. Board v1.0
has only a white power LED.

All pins are defined only in `src/config.h`: SPI0 to the ADS1256 on GP16 (DOUT), GP17 (CS), GP18 (SCLK), GP19 (DIN),
DRDY on GP20, PDWN on GP21.

### Drive

Nema 23 closed-loop stepper motor with **HB808C** driver (PUL/DIR, 24–80 V), stroke 45 mm, "down" (`mot down`) =
clockwise. The 24 V supply sits at the lower end of the driver's range (less torque at high speed). Settings of the
driver (DIP switches, encoder cable): [docs/hardware.md](docs/hardware.md).

A Nema 23 on a spindle can push many times the 50 kg rated load. The force limit in the Pico is fast, but it does
not replace an **emergency stop** or a mechanical end stop.

**Emergency stop (mandatory for operation):** The STOP push-button on J4 is polled by the firmware. If the firmware
hangs, or core 1 is busy with the ADC (self-calibration, up to about 3 s), it has no effect. An emergency stop must
therefore be **hard-wired** and independent of the Pico (EN ISO 13850, design according to EN ISO 13849-1):

- Emergency stop button (latching, normally closed, positive opening) in series with the coil of a safety relay or
  contactor.
- The contactor disconnects the supply of the HB808C. The control board is connected **before** the contactor, so it
  keeps measuring and reports the stop.
- Additionally disable the driver via ENA so that it is off even if the contactor welds: with `mp ena 1` the motor is
  off while the ENA optocoupler is on, so a normally closed (mirror) contact of the contactor goes between HB808C
  ENA− and GND (J2 pin 8) – it closes when the contactor drops out. Do **not** put a break contact in the ENA+ line:
  opening it would switch the optocoupler off and enable the motor.
- After unlatching, the motor must not start by itself: the contactor only picks up again via a separate
  enable button (self-holding). Then recalibrate the stroke, the position is unknown.
- Without ENA, the firmware reminds you of this on the first move after power-up.

**For low noise:** use a shielded 4-wire cable for the load cell with the shield on J3 pin 5, and route it away from
the motor cable and the driver. You can measure the influence of the WLAN radio with `wifi off` / `wifi on` and a
noise comparison.

## Software setup

To only install or update the firmware you don't need the Arduino IDE: see
[Flashing the firmware (UF2)](#flashing-the-firmware-uf2). The steps below build it yourself (development).

1. Install the **Arduino IDE** and add the core **"Raspberry Pi Pico/RP2040/RP2350" by Earle Philhower**
   via the boards manager (developed with version 6.4.0). No other libraries are needed.
2. Clone the repository. The folder must keep its name `OpenSmartPress` so that the
   Arduino IDE opens the sketch.
   ```
   git clone https://github.com/EggCe/OpenSmartPress.git
   ```
3. *Optional (development):* copy `wifi_credentials.example.h` to **`wifi_credentials.h`** and enter SSID and password
   (2.4 GHz networks only). This file is not committed to the repository; it only applies as long as no
   credentials have been saved via the `/wifi` page. Without it the scale starts in the setup hotspot
   (see [WLAN setup](#wlan-setup)).
4. Open `OpenSmartPress.ino`, select board **"Raspberry Pi Pico 2W"**, under *Tools → CPU Architecture*
   **"ARM"** and under *Tools → Flash Size* **"4MB (Sketch: 2MB, FS: 2MB)"**, then upload (any other board or
   RISC-V stops the build with a message). The file system holds the sessions. With arduino-cli:
   ```
   arduino-cli compile --upload -p COM5 --fqbn rp2040:rp2040:rpipico2w:arch=arm,flash=4194304_2097152 .
   ```
5. Open the serial monitor (line ending "New Line"). After start-up the address of the web interface appears:
   ```
   # Wi-Fi connected: http://192.168.x.x  or http://opensmartpress.local
   ```
   Without credentials the name of the setup hotspot appears instead.

Serial monitor messages and commands are English. The German commands of earlier firmware no longer work; the
[glossary](docs/glossary.md#commands-of-earlier-firmware) lists old and new names.

### Flashing the firmware (UF2)

Every [release on GitHub](https://github.com/EggCe/OpenSmartPress/releases) contains the finished firmware as `opensmartpress-<version>-pico2w.uf2`, built by
the GitHub action with the board settings above and without `wifi_credentials.h`.

1. Download the `.uf2` file (optional: compare its SHA-256 with the `.sha256` file next to it).
2. Make sure the drive is at rest. While the Pico is in BOOTSEL mode or restarting, its outputs to the HB808C are
   not driven by the firmware – the STOP button is not read either. Safest: switch off the 24 V of the driver.
3. Hold the **BOOTSEL** button on the Pico, connect it to the PC via USB, release the button. A drive named
   **RP2350** appears.
4. Drag the `.uf2` file onto this drive. The Pico writes it and restarts by itself (the drive disappears).
5. Check the version: web interface *Settings › Firmware*, serial command `i` or key `fw` of the `#CFG` line.

Sessions, settings and WLAN credentials are in the file system part of the flash, which a UF2 file does not
touch as long as the flash layout ("4MB (Sketch: 2MB, FS: 2MB)") stays the same. This has not been checked on
the hardware yet – export important batches (archive `.wza`) beforehand.

A firmware built locally reports the version `dev`; builds of the GitHub action from ordinary commits report
`dev-<commit>` and can be downloaded as an artifact of the action run.

## Operation

### Web interface

| Address | Content |
|---|---|
| `http://opensmartpress.local/` | **Main page** with three views: **Seating** (seating curve, result of the last cartridge, readiness, START/STOP, cartridges), **Analysis** (sorting, distribution, MV, strings, trend, statistics, load data, compare and manage batches), **Settings** (setup, seating sequence, evaluation, appearance, WLAN, developer mode; in developer mode also simulation and log with command line). `/presse` shows the same page. |
| `http://opensmartpress.local/setup` | **Setup assistant** (first start-up, Settings › Start setup): safety, WLAN, scale, drive, drive check, stroke |
| `http://opensmartpress.local/device` | **Scale & drive** (service, **developer mode only**): live scale with history, data rate, smoothing, noise tests, jog mode, stroke calibration, stiffness test, log |
| `http://opensmartpress.local/wifi` | WLAN setup: search networks, credentials, device name, hotspot (Settings › WLAN) |

If `opensmartpress.local` does not work, use the IP address from the serial monitor. The pages are stored in the
Pico's flash and need no internet. The "Help" button opens [help.md](help.md) (or the German
[help.de.md](help.de.md)) on GitHub (this needs internet): every control and figure explained, tuning tips, calibration.

The interface speaks the reloader's language: a press is called a **cartridge**, a session a **batch** (German
"Los"), the tool the **die**, the mean plateau force **neck tension**, the insertion peak **breakaway force**;
manufacturer lots of bullets and cases are called **lot** (German "Charge"). Commands, log and file formats keep the
technical names (`batch`, `press`).

**Language and colour scheme:** at the top right **DE / EN** switches the language and sun/moon switches between
**light** and **dark**; Settings › Appearance additionally offers "System" (follows the laptop/tablet, default). Both
are stored in the browser and apply to all pages; without a language choice the browser language decides. Switching
is instant and does not reload the page, so it also works while the drive is moving. Number and date formats follow
the language, and so do the browser's CSV exports (German: `;` and decimal comma, English: `,` and decimal point).
The log and the Pico's feedback messages are always English; the server-side batch export (`/batch/export`) has
English column names in both languages.

Designed for a laptop or tablet at the loading bench (from about 1180 px width the Seating view fits on one screen
without scrolling; on touch devices every control is at least 48 px high); on a phone the cards stack. No access
protection. While the drive is moving, a STOP bar appears at the bottom; responses and errors of the Pico briefly
appear at the bottom right; without a connection a red bar locks the command buttons (except STOP).

**Seating – seating curve, result, readiness and START** (batch of 10 cartridges, aligned from contact, with neck
tension window, plateau line and the indicators of one cartridge):

![Seating: seating curve, result and START](docs/press-view.png)

**Seating – cartridge table and details of the selected cartridge** (class, case, MV, CBTO, remark, indicators with
deviation from the mean):

![Seating: cartridge table and details](docs/stats-view.png)

**Settings – seating sequence, evaluation, appearance and simulation** (light mode):

![Settings in light mode](docs/settings-view.png)

**Analysis – sorting, distribution, "Is sorting worth it?" (neck tension ↔ MV) and strings:**

![Analysis: sorting, distribution and strings](docs/eval-view-1.png)

**Analysis – trend over the cartridges and batch statistics:**

![Analysis: trend and statistics](docs/eval-view-2.png)

**Scale & drive (developer mode) – live scale, history and drive:**

![Scale & drive](docs/weight-view.png)

(The screenshots show the German interface.)

**Recommended basic settings for weighing:** 2000 SPS, smoothing 0.5 s, statistics 2–5 s.

### First start-up (setup assistant)

1. **WLAN:** without credentials the scale opens its setup hotspot (see [WLAN setup](#wlan-setup)). Once
   connected, the WLAN page shows the address to open from your own network.
2. As long as the setup is not completed, the main page opens the **setup assistant** `/setup` by itself
   (not in developer mode; "Later" closes it for this browser tab – seating stays locked by the firmware anyway):
   - **Safety:** confirm the notes (hard-wired emergency stop, no cartridge, hands out of the press area). Every
     step that moves the drive additionally asks for its own checklist.
   - **Scale:** data rate 2000 SPS, tare, test weight (`k <g>`), zero check, save. The drive only moves with a
     calibrated scale.
   - **Drive:** pulses per revolution (HB808C DIP switches), spindle pitch and gear ratio → steps per mm, usable
     stroke, maximum force, ENA and ALM.
   - **Check drive:** 2 mm up – confirm the direction (otherwise `mp dir` is switched), 10 mm up – measure the
     travel (otherwise steps per mm are corrected), then `setup drive ok`. Without this confirmation the firmware
     refuses the stroke calibration and pressing; changing `mp spmm`, `dir` or `inv` resets it.
   - **Stroke:** calibrate the end point (`mot cal`) with the return distance (`mp calreturn`).
   - **Done:** `setup done`, saved with `s`.
3. Run it again from Settings › **Start setup** after changing the load cell, drive or mechanics.

**Developer mode** (Settings › Developer mode, stored per browser) shows the simulation, the page Scale & drive
(`/device`) and the log with command line. Without it these stay hidden; `/device` redirects to the settings.

### WLAN setup

The credentials are set without new firmware and are stored in `/wlan.bin` in flash (kept across firmware
updates).

1. If the scale has no credentials, it opens the **open WLAN `OpenSmartPress-XXXX`** at power-on (XXXX = end of the
   MAC address). The same happens if the configured network has not been reachable for 2 minutes since power-on,
   if **START and STOPP are pressed together** at power-on, or with `wifi hotspot` or the button "Open hotspot"
   on the `/wifi` page.
2. Connect a phone or laptop to `OpenSmartPress-XXXX`. The setup page opens by itself (sign-in page); otherwise open
   `http://192.168.42.1/wifi` (the address is also shown in the serial monitor).
3. **Search networks**, tap a network, enter the password, optionally a device name (e.g. `presse-2`, then
   `http://presse-2.local`; needed when several scales share a network), **Save and connect**.
4. Once connected, the page shows the new address and the hotspot closes after 60 s. Then reconnect the phone to
   your own WLAN. If it fails (wrong password, network not found), the hotspot stays open and the page shows why.
   Opened by hand (buttons, `wifi hotspot`, button), it stays open until new credentials are saved or it is
   closed; while the scale is connected it closes at the latest after 10 min without a device in the hotspot.

Through the hotspot **only the WLAN page** is reachable, not the other pages (every other address
is redirected to `/wifi`). The hotspot is open, i.e. without a password: while it is open, anyone within radio
range can change the credentials. That is why it only runs for setup. The network can also be changed later from
the configured network via `/wifi`; if the new network is not reachable for 2 minutes, the hotspot opens again.
Over USB it works without the hotspot: `wifi ssid <SSID>`, `wifi pw <password>`, `wifi ok`.

A connection attempt stalls core 0 for up to a few seconds. It therefore never runs while the drive is moving,
and with the hotspot open only while no device is connected to the hotspot.

### First steps over USB (without the assistant)

1. Let the device warm up for 15–30 minutes.
2. Unload the cell, press **Tare** (or `t`).
3. Place a known weight in the centre, preferably 5 kg or more, then calibrate: `k 5000 10000`
   (weight in grams, number of samples).
4. Save with `s`.

### Commands

In the input field of the web interface or in the serial monitor. `h` shows all commands.

| Command | Function |
|---|---|
| `t [n]` | tare from n samples |
| `k <g> [n]` | calibrate with a known weight in grams |
| `f <c/g>` | set the calibration factor directly (counts per gram) |
| `r <sps>` | data rate (step at 7.68 MHz; with the control board's 8 MHz crystal × 1.0417, e.g. 2000 → 2083 SPS): 2.5 5 10 15 25 30 50 60 100 500 1000 2000 3750 7500 15000 30000 |
| `fl <s>` | smoothing in seconds (0 = off) |
| `ws <s>` | duration of the live statistics on the web |
| `n [n]` | noise analysis |
| `nv [s] [sps …]` | noise comparison of several data rates |
| `m <0..4>` | USB output: 0 off, 1 readable, 2 CSV, 3 Arduino plotter, 4 binary |
| `cfg` | send the `#CFG` line (conversion values) |
| `wifi [on\|off]` | WLAN status or switch on/off |
| `wifi ssid <SSID>` / `wifi pw <password>` / `wifi name <name>` / `wifi ok` | prepare WLAN credentials (case-sensitive, spaces allowed; `wifi pw` without a value = open network) and save and connect with `wifi ok` |
| `wifi hotspot [off]` | open or close the setup hotspot |
| `wifi forget yes` | delete the WLAN credentials, open the hotspot |
| `wd` / `wd test 0\|1` | watchdog status / hang core 0 or 1 for a test (triggers a restart) |
| `enc` / `enc 0` / `enc off` | encoder test: count the quadrature on GP10/GP11 (1 revolution = 4 × line count) / zero the counter / stop |
| `i` / `d` / `c` | status / ADS1256 registers / ADC self-calibration |
| `s` | save settings to flash |
| `x` | cancel the running job |
| `init` | re-initialise the ADS1256 |
| `w yes` | factory settings (deletes tare and calibration) |

### Setting up the drive and calibrating the end point

1. Set `mp spmm <steps per mm>` (microsteps per revolution × gear ratio / spindle pitch, e.g. 320).
   The motor does not move before that.
2. Scale calibrated, data rate 2000 SPS. Below 500 SPS or without a calibrated factor the drive does not move.
3. Check the direction: `mot down 1` must move down, otherwise `mp dir 0`/`1`. Verify the distance with `mot down 10`.
4. First moves with a small force limit: `mp fmax 2000`. Once direction and distance are right:
   `setup drive ok`, save with `s`. Without it `mot cal` and pressing are refused (the setup assistant does this
   check with guidance); a later change of `mp spmm`, `dir` or `inv` resets it.
5. **End point calibration** (calibrate stroke) with the web button or `mot cal`, tool resting on the cell:
   - slowly down until the load rises by more than 100 g: **tool end point** = new zero point,
   - on to contact + 10 steps or 50 kg (whichever comes first): **actual end point**,
   - back to the start position, or with `mp calreturn <mm>` to this many mm above the tool end point
     (0 = start position, at most the usable stroke `mp stroke`, even above the start position); contact depth, end point, force and stiffness are written to the log.

During every downward move, core 1 checks every sample in the ADC interrupt and stops within one step.
Stop at any time with `x`, the Esc key in the browser, the STOP button or the STOP push-button.

| Command | Function |
|---|---|
| `mot` | status, position, last calibration |
| `mot cal` | end point calibration (calibrate stroke) |
| `mot down <mm>` / `mot up <mm>` / `mot s <n>` | jog mode (`s` = steps, + = down) |
| `mot zero` / `mot on` / `mot off` | set position 0, motor current on/off |
| `mot stop` | stop (also `x` and the STOP push-button) |
| `mp` / `mp <name> <value>` | show/set parameters: `spmm dir inv ena alm vsearch vjog acc stroke over contact fmax calreturn approach vpress vapproach vreturn hold compl diestop stopforce` |
| `setup` | state of the setup (WLAN, scale, drive, drive checked, stroke, completed) |
| `setup drive ok` | mark direction and travel of the drive as checked (required for `mot cal` and pressing; then `s`) |
| `setup done` / `setup reset` | complete the setup (only when everything is done) / reset it (assistant again, drive check again); then `s` |

### Pressing (production)

On the main page `http://opensmartpress.local/` (Seating view):

Readiness is shown on the right as a checklist; while something is open, START is locked and the reason is shown
below it. The setup assistant (Settings › Start setup, `/setup`) walks through everything once at the first start-up.

1. **Insert the die and tare** – the weight of the die is subtracted.
2. **Calibrate stroke** (without cartridge, required after every power-up): die end point = path 0, plus the
   actual end point (contact + `over` steps or `fmax`).
3. **Select or create a batch** ("Batch" button in the header; internally a session).
4. **Insert the cartridge, START** (button on the page, START push-button or `press`): with `vapproach` (default 3 mm/s) to `approach` mm
   (default 5, at most 45 mm, as close above the workpiece as possible) above the
   tool end point, with `vpress` to the **calibrated end point** (earlier at `fmax`), hold for `hold` ms, return with `vreturn` (default 3 mm/s).
   With **compliance compensation** (`mp compl <µm/N>`, value from the stiffness check) the end point moves deeper by
   the frame deflection at the current force (compliance × (force − force at calibration)), so every cartridge is
   seated down to the die end point; a die stop (force rising as steeply as on the frame) ends seating earlier.
   For dies whose cap ends the seating mechanically, **`mp diestop 1`** seats until this stop is detected (up to 0.5 mm
   beyond the end point); it then presses on by `mp stopforce <g>` (default 9000 g); a press without a detected stop gets the status "not seated" and does not count in the statistics.

Each press is drawn as a **force over path** curve and saved to flash immediately (about 200 presses).
All presses of a session are overlaid; clicking a curve or table row shows peak force, final force, contact,
press depth, mean force, standard deviation, range, press work and times, each with the deviation from the session
mean. The session statistics summarise mean, σ and range of all indicators.
Sessions can be created, opened, renamed, deleted and exported as **CSV** (Excel: semicolon, decimal comma) or
**JSON**. Aborted presses are saved with a mark and do not count towards the statistics.
When storage runs low, **Archive** saves a batch losslessly as a `.wza` file on the PC; it can then be deleted and
loaded back later (also onto another Pico) with **Import batch archive …**.
**Import additional data …** takes notes, MV and remarks from the range back into their batch (file of the
smartphone companion, three-way merge with the batch's current data; see [companion/README.md](companion/README.md)).
**Analysis** (in the browser from the stored curves, settings on the page):
curves optionally aligned **from contact**; **joining force** without the end stop at the end point; **insertion peak**;
**plateau line** in an adjustable window (slope, intercept, **smoothness** = scatter around the line, work);
**largest force drop** marked as **suspected crack** (default from 5 % within 0.05 mm); **force in path windows** from
contact; **trend chart** of an indicator over the presses with ±3σ. "Analysis as CSV" exports everything.
For **bullet seating** (reloading): mean plateau force, compression (compressed powder), force relaxation during hold,
frame deflection; **sorting** into class A / B / reject around the median or a target value, with a large display of
the latest press and a sound on rejects; distribution, strings, median/MAD/ES/Cpk; case numbers, MV, CBTO and flyers
per round, load data per session; **chronograph import** (CSV) with correlation value ↔ MV; **comparison of two
sessions** (mean curves, Welch t-test and F-test). Details in [help.md](help.md#reloading-seating-bullets).
In the simulation the curves have an insertion peak, and roughly every twelfth press gets a crack.

The **force unit** can be selected above the chart and under Settings › Appearance (**N, kg, lbs**) and applies to the chart, indicators, statistics
and CSV export; the browser remembers the choice. Data is always stored in N, the JSON export stays in N.
With **Axes …** the range (auto or fixed from/to) and the grid (spacing of the grid lines) can be set separately for
path and force.

**Curve resolution:** The Pico stores at most 1984 path segments over the press path (force averaged per segment).
If the main page is open during the press, the browser additionally fetches **every single sample**
(`GET /press/raw`, every 100 ms; buffer in the Pico 16384 samples ≈ 8 s at 2000 SPS) and stores it in its
IndexedDB. From this it builds a curve with one point per motor step (e.g. 1.25 µm at 800 steps/mm), which is used
for the selected curve, the analysis and the "Raw data CSV" download (time, path, force, phase incl. hold time).
Presses with raw data are marked **R** in the table. Without raw data (page was closed,
WLAN gap longer than the buffer, other browser) the Pico curve applies. Details in
[help.md](help.md#curve-resolution).

**Simulation without motor:** `sim on` (or the switch under Settings › Simulation). The step pulses go nowhere, the
position still counts; the force is calculated from the position: a virtual tool (default 15 mm below
the current position) and per press a virtual workpiece (default 3 mm high) with a random peak force
(default **25–35 kg**) plus noise. All values (press speed, tool distance, joining path, force range,
noise, crack rate, insertion peak) can be set in the **"Parameters …"** window next to the switch or with
`sim par` / `sim <name> <value>`; the browser remembers them, the Pico only until restart. ADC and load cell must be
connected (they provide the clock), `mp spmm` must be set, a calibration of the scale is not needed. Then calibrate
the stroke and press as usual. Simulated presses are marked in the table and export. The
simulation is off after every restart.

Requirements for START: ADC measuring at at least 500 SPS, scale calibrated, stroke calibrated since power-up,
session active, enough storage, drive above the end point. If something is missing, the page states the reason.

| Command | Function |
|---|---|
| `press` / `press x` | start / abort a press |
| `sim on` / `sim off` | simulation without motor on/off (see above) |
| `sim par` / `sim <name> <value>` | simulation parameters: `tool path fmin fmax noise crack peak` |
| `batch` | show sessions and storage usage |
| `batch new <name>` / `batch select <no>` / `batch close` | create / open / close a session |
| `batch delete <no> yes` | delete a session |
| `batch delpress <no> yes` | delete a single press of the active session (also via a button in the cartridge details) |
| `mp approach <mm>` / `mp vpress <mm/s>` / `mp hold <ms>` | approach point (0–45 mm, default 5), press speed, hold time (then `s`) |
| `mp vapproach <mm/s>` / `mp vreturn <mm/s>` | pressing: approach to the approach point and return (0.1–50 mm/s, default 3 each) |

### Stiffness check up to 20 kg

In the browser: button **"Check stiffness …"** under Scale & drive (`/device`, drive card), see
[help.md](help.md#checking-the-stiffness). The drive loads the cell step by step up to the target force
(default 20 kg) and back, tool resting on the cell, **without workpiece**. Output: stiffness in kg/mm,
linearity, hysteresis (loading vs. unloading) and zero return. The main page uses the loading curve (taken over
in the browser or loaded as CSV) to subtract the machine's compliance from the path (Analysis card,
"Subtract compliance").

After every completed check the page also saves the result on the Pico (`POST /stiffness` → `/steif.json`, the
previous one is replaced); the MCP tool `measurement_diagnosis` reports it. Layout (units g and mm, written by the
browser, the Pico only checks the `{ }` frame and the size ≤ 12 KB):

```
{"v":2, "time":<unix s>,
 "settings":{"target_g","points","distance_mm","settle_s","spmm","factor","sps"},
 "result":{"k_g_mm","peak_g","x_peak_mm","r2","lin_percent","hyst_percent","zero_g","n","x0_mm","xa_mm","xb_mm"},
 "columns":["phase","path_mm","force_g","spread_g"], "points":[["zero|loading|unloading", mm, g, g], …]}
```

### AI agents (MCP)

The Pico serves an [MCP](https://modelcontextprotocol.io) server at `http://<IP address>/mcp` (also
`http://opensmartpress.local/mcp`). Any AI agent with MCP support on the same network can use it to read all data
and evaluate it further: trends, relationships between plateau force and muzzle velocity, outliers, the state of
the measuring chain. The IP address is shown on the WLAN page and by the tool `device_status`; use it when the
agent's computer cannot resolve `.local` names.

Transport: MCP "Streamable HTTP", stateless, JSON-RPC 2.0 via `POST`; every answer is `application/json` (no SSE
stream, `GET /mcp` → 405). Protocol versions 2024-11-05 to 2025-11-25. Tool results are JSON as text; the field
names are English (like the JSON export); only the stored additional data keep their German keys. The server's `instructions` explain the terms and units for the agent.

| Tool | Content |
|---|---|
| `device_status` | firmware version and build date, readiness (otherwise the reason), drive state, position, current force, sensor monitor, simulation, setup, stroke calibrated, active batch, storage, WLAN |
| `device_config` | technical parameters: ADC (clock, data rate, PGA, µV/count), scale (tare, factor, sensitivity in mV/V, resolution N/count, smoothing, limits), drive, stroke calibration, press process, simulation, load cell datasheet values |
| `measurement_diagnosis` | live noise (last seconds at full data rate), last noise analysis (`n`) and noise comparison (`nv`), **zero point at rest** between presses (one entry per 2 min for up to 8 h: mean, scatter, time at rest; linear drift in N/h – temperature drift and creep after load), **stiffness** (N/mm, compliance µm/N) from the saved [stiffness check](#stiffness-check-up-to-20-kg) with linearity, hysteresis, zero return and – with `history` – all measuring points, otherwise from the stroke calibration if it goes at least 0.05 mm and 20 N beyond the contact (else `determined: false` with the reason), lost samples. Argument `history` (default true) |
| `list_batches` | all batches (sessions) with name, note, number of presses |
| `batch_overview` | indicators per press of a batch (keys as in the JSON export) plus the main page's additional data (load data, case, MV, CBTO); arguments `batch` (default: active batch), `from`, `max` (≤ 500, paging via `next_nr`), `extra` |
| `press_curve` | force-path curve of one press, `[path_mm, force_N, t_ms]`, averaged down to `max_points` (default 400, ≤ 1984); arguments `batch`, `nr` |

While the drive is moving, `batch_overview` and `press_curve` answer with an error (`isError`), the other tools
always work. **None of the tools changes anything:** pressing, moving and settings stay with the web interface.

Connecting (if `opensmartpress.local` does not resolve, use the IP address from the serial monitor):

```
claude mcp add --transport http opensmartpress http://opensmartpress.local/mcp
```

Clients with a JSON configuration use `{"mcpServers": {"opensmartpress": {"type": "http", "url": "http://opensmartpress.local/mcp"}}}`;
clients that only support stdio can use a bridge such as `npx mcp-remote http://opensmartpress.local/mcp --allow-http`.
Cloud agents (e.g. connectors in a web chat) cannot reach the Pico on the local network; the agent must run on a
computer in the same network. Do not expose the Pico to the internet (no password, see notes). Test without an agent:

```
curl -X POST -H "Content-Type: application/json" -d "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"tools/call\",\"params\":{\"name\":\"measurement_diagnosis\",\"arguments\":{\"history\":false}}}" http://opensmartpress.local/mcp
```

Protection against DNS rebinding (a foreign web page in the browser that points its name at the Pico's IP): if a
request carries an `Origin` header (browsers always do), it must be an IP address, `localhost` or a `.local` name,
otherwise 403. Agents outside a browser send no `Origin`.

## Example measurement: noise by data rate

Unloaded cell in the press, motor powered (standing still), WLAN on, PGA 64, factor 11.62 counts/g, 3 s each
(noise comparison in the web UI or `nv`; earlier test setup with ADS1256 module and 7.68 MHz crystal, not yet
repeated on the control board):

| SPS | σ single value | σ after averaging to 10 SPS | effective resolution |
|---:|---:|---:|---:|
| 100 | 33.0 counts (2.84 g) | 0.75 g | 19.0 bit |
| 500 | 48.8 counts (4.20 g) | 0.58 g | 18.4 bit |
| 1000 | 63.0 counts (5.42 g) | 0.49 g | 18.0 bit |
| 2000 | 78.2 counts (6.73 g) | 0.52 g | 17.7 bit |
| 3750 | 106.8 counts (9.19 g) | 0.42 g | 17.3 bit |
| 7500 | 143.5 counts (12.35 g) | 0.47 g | 16.8 bit |
| 15000 | 181.7 counts (15.64 g) | 0.40 g | 16.5 bit |
| 30000 | 210.3 counts (18.10 g) | 0.62 g | 16.3 bit |

At a high data rate every single value is noisier, but after averaging 500–15000 SPS are equally accurate
(0.4–0.5 g, differences within the uncertainty of a 3 s run). Compared with an earlier measurement without the motor
(factor 10.06), the noise from 1000 SPS up is only 3–6 % higher in counts: the powered driver hardly interferes.
The values depend strongly on the setup, supply and environment.

## Software structure

The two cores (Cortex-M33) of the RP2350 share the work:

| Core | Tasks |
|---|---|
| Core 1 | All access to the ADS1256: initialisation, data rate, calibration, DRDY interrupt. Every sample goes into a ring buffer with a sequence number and time stamp. Also the drive: step generation via PWM, ramps, the end point calibration sequence, force monitoring in the ADC interrupt, push-buttons and alarm input. |
| Core 0 | Processing (smoothing, statistics, monitoring, tare/calibration), USB, WLAN and web server. Jobs for the ADC go to core 1 via a mailbox. |

In the arduino-pico core without FreeRTOS, WLAN code may only run on core 0, hence this split.

The program code is in `src/`; the Arduino IDE compiles this folder automatically. Identifiers, comments and
file names in it are English (terms: [docs/glossary.md](docs/glossary.md)).

```
OpenSmartPress/
├── OpenSmartPress.ino        setup/loop (core 0) and setup1/loop1 (core 1)
├── wifi_credentials.example.h template for wifi_credentials.h (optional WLAN default for development)
├── LICENSE                    CC BY-NC-SA 4.0 (whole project)
├── src/
│   ├── config.h               pins, reference, rated load, limits
│   ├── adc.*                  ADS1256 object, mailbox core 0 → core 1, init, data rate
│   ├── processing.*           fetch samples, overload/clipping warning, DRDY timeout
│   ├── filter.*               smoothing (moving average over a time)
│   ├── statistics.h           Welford statistics, result of a noise measurement
│   ├── jobs.*                 tare, calibration, noise analysis, noise comparison
│   ├── usb_output.*           output modes readable/CSV/plotter/binary, #CFG line
│   ├── commands.*             commands from serial monitor and web interface
│   ├── motor.*                drive on core 0: parameters, safety checks, messages
│   ├── settings.*             settings in flash (/einst.bin, fallback EEPROM): tare, factor, drive;
│   │                          WLAN credentials (/wlan.bin)
│   ├── message.*              messages to USB and web log
│   ├── archive.h              batch archive (.wza): layout, chunked reader (export/import)
│   ├── json_reader.h          minimal JSON reader for requests (MCP)
│   ├── zero_point.h           zero point at rest over time (drift, MCP diagnostics)
│   ├── checksum.*             CRC-32 (flash) and CRC-8 (binary frame)
│   ├── frame.h                USB binary frame (mode 4)
│   ├── welford.h              Welford statistics (mean, variance)
│   ├── watchdog.*             hardware watchdog for core 0, heartbeat monitoring of core 1, stack usage
│   ├── press.*                press process: start check, force-path curve, indicators
│   ├── batches.*              sessions and presses in flash (LittleFS)
│   ├── drivers/
│   │   ├── ADS1256.*          RDATAC continuous mode, interrupt (in RAM), ring buffer, gap detection
│   │   ├── Drive.*            HB808C: PWM steps, ramps, end point calibration, force monitoring
│   │   ├── DieStopGuard.h     die stop detection when seating
│   │   ├── LoadFilter.h       load averages for force monitoring
│   │   └── SensorGuard.h      sensor fault: reading clipped or frozen
│   └── web/
│       ├── wifi_manager.*     WLAN connection, mDNS, setup hotspot, command 'wifi'
│       ├── wifi_web.cpp       routes of the WLAN page, redirect of hotspot requests
│       ├── webserver.*        HTTP routes, JSON for /data
│       ├── press_web.cpp      main page routes (/, /press/…, /batch…), sessions, export
│       ├── mcp_web.cpp        MCP interface for AI agents (POST /mcp, read-only tools)
│       ├── live_data.*        chart points and live statistics
│       └── pages/             device.h (scale & drive), press.h (main page: seating, analysis, settings), wifi.h (WLAN), style.h,
│                              language.h (DE/EN); gz/ = gzip versions served by the firmware
├── tools/motortest/          separate sketch for the drive only (troubleshooting, WITHOUT force monitoring;
│                             commands via serial monitor/plotter, 'h' = help)
├── tools/check_language.py    checks that every web UI text has a German translation
├── tools/check_ram.py          checks after compiling that the interrupt routines call nothing in flash
├── tools/pack_pages.py        generates src/web/pages/gz/ from the pages (run after every page change)
├── tools/check_mcp.py          checks that the MCP tool list in mcp_web.cpp is valid JSON
├── tools/build_companion.py   builds the smartphone companion from the press page into companion/dist/
├── tests/host/                tests of the hardware-independent logic on the PC (sh tests/host/run.sh)
├── .github/workflows/         CI: tests, translations, compile without warnings, RAM limit, interrupt code in RAM
├── companion/                 smartphone companion for the range (web app, GitHub Pages; concept and file format)
├── docs/                      hardware data (hardware.md / hardware.de.md), screenshots
├── 3dprint/                   3D-printed press frame (STL, STEP, FreeCAD), see 3dprint/README.md
└── pcb/                       control board (KiCad 10, v1.0): steuerplatine/ is generated by werkzeug/platine_erzeugen.py
```

### Data formats

**USB, binary mode (`m 4`):** 8 bytes per sample

| Byte | Content |
|---|---|
| 0–1 | sync word `A5 5A` |
| 2–3 | sequence number, uint16 little-endian (gap = lost samples) |
| 4–6 | sample in counts, int24 little-endian, two's complement |
| 7 | CRC-8 (polynomial 0x07, initial value 0x00) over bytes 2–6 |

Text messages always start with `#` and can appear between the frames. The `#CFG …` line contains all
conversion values (data rate, µV per count, tare, factor) and is sent after every change. It also carries
`fw` (firmware version: release tag, `dev-<commit>` from the GitHub action, `dev` when built locally) and
`fw_date` (build date, `YYYY-MM-DD`):

```
grams = (counts − tare) / factor
µV    = counts × uv_count
```

**USB, CSV mode (`m 2`):** `seq,t_us,raw` (sequence, time in µs, raw counts) as integers.

**HTTP:**

| Address | Content |
|---|---|
| `GET /` / `GET /device` | main page / scale & drive, gzip-compressed (`Content-Encoding: gzip`). Also while the drive is moving: the Pico sends in 2 KB pieces and drains the buffers for samples and the press recording in between. The main page asks before leaving while the drive is moving (otherwise the browser's raw data of the running press would be incomplete). |
| `GET /setup` | setup assistant (gzip) |
| `GET /style.css` / `GET /language.js` | shared stylesheet / language switch with the German texts of all pages (gzip, cached for 5 min) |
| `GET /data?p=<point>&l=<log>` | JSON: configuration (`cfg.setup` = setup bits: 1 drive checked, 2 completed), chart points (time, mean, min, max, smoothed), statistics, drive, new log lines |
| `POST /cmd` with `c=<command>` | executes a command (header `X-OpenSmartPress: 1` required, see below) |
| `GET /press/status` | JSON: firmware version (`fw`, build date `fwd`), readiness, drive, setup bits (`setup`), active session, live curve, raw data status, new log lines |
| `GET /press/raw?id=&from=` | binary: every sample of the running/last press from sample `from` (header 48 bytes + 8 bytes per sample, format in `src/web/press_web.cpp` and `src/press.h`) |
| `GET /batches` | JSON: all sessions (`id`, `name`, `n`, `created` text, `et` creation Unix time, `note`) and storage usage |
| `GET /batch/index?id=` / `GET /batch/press?id=&nr=` | binary: headers of all presses / one press (format in `src/batches.h`) |
| `GET /batch/export?id=&f=csv\|json` | export for download (the JSON contains the additional data under `batch.extra`) |
| `GET /batch/archive?id=` | batch archive `batch_NNNN.wza`: all files of the batch folder unchanged (layout see below); 409 while the drive is moving |
| `POST /batch/import` | body = batch archive (`application/octet-stream`), header `X-OpenSmartPress: 1` → `{"ok":1,"id":<no>}` or 422 (reason in the log). The old number is kept if it is free, otherwise the next free one is used; the active batch stays active |
| `GET /batch/extra?id=` / `POST /batch/extra?id=` | additional data of the main page (`/s/<id>/zusatz.json`: load data, sorting, next case number, per press case/MV/CBTO/flyer/remark, range data `stand` of the companion) read (`{}` without a file) or replace: body = JSON object as `text/plain`, at most 16 KB, header `X-OpenSmartPress: 1`; 409 while the drive is moving |
| `POST /batch` with `a=new\|select\|close\|edit\|delete\|delete_press` | manage sessions (new/select/close/rename/delete; `delete_press` with `id` and `nr` deletes one press; header `X-OpenSmartPress: 1`) |
| `GET /stiffness` / `POST /stiffness` | last stiffness check (`/steif.json`, layout see [stiffness check](#stiffness-check-up-to-20-kg)) read (`{}` without a file) or replace: body = JSON object as `text/plain`, at most 12 KB, header `X-OpenSmartPress: 1`; 409 while the drive is moving |
| `POST /time` with `t=<unix>&tz=<min>` | time from the browser (header `X-OpenSmartPress: 1`) |
| `POST /mcp` | MCP interface for AI agents: JSON-RPC 2.0, read-only tools, see [AI agents (MCP)](#ai-agents-mcp). No `X-OpenSmartPress` header needed (changes nothing); `Origin` only IP, `localhost` or `.local` |
| `GET /wifi` | WLAN page; the only page through the setup hotspot (everything else: 302 redirect to it) |
| `GET /wifi/status` | JSON: hotspot (`hotspot`, `hs_ssid`, `hs_ip`, `closes_in` = s until it closes), connection (`connected`, `ssid`, `ip`, `name`, `rssi`), `error` (1 network not found, 2 wrong password, 3 failed). The password is never sent. |
| `GET /wifi/networks` | JSON: result of the network search, `[ssid, rssi, open]` per network (`{"scanning":1}` while it runs) |
| `POST /wifi` with `a=scan\|save\|hotspot_on\|hotspot_off\|forget` | start network search, save credentials (`ssid`, `pw` – if missing, the current one is kept –, `name`), open/close hotspot, delete credentials (header `X-OpenSmartPress: 1`) |

Writing requests (`POST /cmd`, `/batch`, `/batch/extra`, `/batch/import`, `/stiffness`, `/time`, `/wifi`) must send the header `X-OpenSmartPress: 1`, otherwise the
Pico answers with 403. A browser only sets such a header for a foreign web page after a
CORS preflight, which the Pico never allows. So no other web page (link, image, form) can trigger a command or
a move. From the command line:

```
curl -X POST -H "X-OpenSmartPress: 1" --data "c=i" http://opensmartpress.local/cmd
```

**Batch archive (`.wza`, `src/archive.h`):** all files of `/s/<id>/` unchanged (little-endian). Header 16 bytes:
`"WZA1"` | version u16 (1) | number of files u16 | sum of file sizes u32 | batch number u16 | 0 u16. Then per
file: name (16 bytes, padded with `\0`, `[a-z0-9._]`) | size u32 | content | CRC-32 of the content. `meta.bin` comes
first. Import writes into a new folder carrying the marker `import.lauf` and creates `meta.bin` (with the new
number) last; a marker left behind by a power failure is cleaned up at the next start. Saving and restoring from
the command line:

```
curl -o batch_0007.wza "http://opensmartpress.local/batch/archive?id=7"
curl -X POST -H "X-OpenSmartPress: 1" -H "Content-Type: application/octet-stream" --data-binary @batch_0007.wza http://opensmartpress.local/batch/import
```

## Notes

- The web interface has **no password protection**. Anyone on the same WLAN can tare, calibrate, change the
  data rate and move the drive. The `X-OpenSmartPress` header only protects against foreign web pages in the
  browser, not against programs on the network. Therefore only operate the press on a private, trusted WLAN.
  The MCP interface (`/mcp`) only reads, but it gives every device on the network all measured data.
- When saving (`s`) and when changing rates, a few samples are lost; they are counted.
- `wifi off` (WLAN off) can only be undone over USB.
- The **setup hotspot is open** (no password) and only meant for setup; only the WLAN page is reachable through
  it. Anyone within radio range while it is open can change the credentials. The WLAN password is stored in plain
  text in the Pico's flash.
- **Watchdog:** If core 0 hangs for more than 8 s, the Pico restarts. Core 1 constantly reports with a
  heartbeat; if it stops for more than 1 s, core 0 immediately blocks the step pulses and restarts. After such a
  restart there is a warning in the log, `wd` shows the reason. Unsaved tare/calibration is lost.
  `wd` also shows the maximum stack each core has used since start-up.
- **Saving settings (`s`):** The firmware writes `/einst.neu`, reads it back and renames it to
  `/einst.bin`. A power failure during this always leaves the old or the new version. Older firmware
  stored in the EEPROM area; these values are taken over on the first start and written to the file with `s`.
- **Tests:** `sh tests/host/run.sh` (needs g++, on Windows e.g. in WSL) checks CRC, binary frame, statistics,
  sensor fault detection, batch archive, the MCP JSON reader and the zero point history on the PC. `python tools/check_language.py` checks that every text of the web interface has
  a German translation. The GitHub action `.github/workflows/firmware.yml` runs these checks and
  compiles the firmware; it fails on compiler warnings, more than 410 000 bytes of static RAM, outdated gzip pages
  (`python tools/pack_pages.py --check`) or a call into flash from interrupt code (`python tools/check_ram.py <build-folder>` after
  `arduino-cli compile --build-path <build-folder>`).
- **Releases:** a tag `v<version>` on `main` (`git tag v1.0.0`, `git push origin v1.0.0`) makes the action build
  the firmware with this version (`fw_version.h`, see `src/version.h`), run all checks and create a GitHub release
  with `opensmartpress-<version>-pico2w.uf2` and its SHA-256. A tag with a hyphen (`v1.0.0-rc1`) becomes a
  pre-release. Every other run keeps the `.uf2` as an artifact.

## Licence

The whole project (firmware, tools, tests, control board `pcb/`, 3D-printed parts `3dprint/` and documentation) is
licensed under the [Creative Commons Attribution-NonCommercial-ShareAlike 4.0 International](https://creativecommons.org/licenses/by-nc-sa/4.0/)
licence (`CC-BY-NC-SA-4.0`), see [LICENSE](LICENSE):

- **Attribution:** give credit, link the licence and state your changes.
- **NonCommercial:** no commercial use – in particular no selling of the firmware, boards, devices, kits or parts
  built from this project. For a commercial licence, contact the author.
- **ShareAlike:** modified versions must be published under the same licence.

Versions published before this change (up to `v0.9.0-rc1` and `steuerplatine-v1.0`) remain available under their
previous licences (GPL-3.0-or-later / CERN-OHL-S-2.0).

Copyright © 2026 EggCe
