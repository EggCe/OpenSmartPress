# Help & tips – EcklC OpenSmartPress

**English** · [Deutsch](help.de.md)

This page explains every control and every figure of the web interface and gives recommendations for typical tasks.
All values refer to this setup: 50 kg load cell with 1.0–2.0 mV/V, 5.00 V excitation from the LT3042,
ADS1256 with PGA 64. Wiring, data formats and file layout are in the [README](README.md).

The web interface can be switched between German and English (**DE / EN**, top right on every
page). The log, the Pico's messages and the commands are always English, see the [command table](#commands).

**Contents:** [Quick start](#quick-start) · [Setup](#setup) · [Signal path](#signal-path) · [Controls](#controls) ·
[Figures](#figures) · [Data rate](#data-rate) · [Tips](#tips) · [Calibration](#calibration) ·
[Drive](#drive) · [Pressing](#pressing) · [Commands](#commands)

---

## Quick start

### Recommended basic settings for weighing

| Setting | Value | Why |
|---|---|---|
| Data rate | 2000 SPS | After averaging, 500–15000 SPS are equally accurate (σ @10 SPS 0.4–0.5 g); 2000 SPS is in that range and puts little load on the Pico and WLAN. |
| Smoothing | 0.5 s | Steady reading that still reacts to load changes after about 0.25 s. |
| Statistics | 2–5 s | Enough values for a stable σ, but short enough to see changes. |
| Window | 10 s | Shows settling and drift without details disappearing. |
| Min/max band | on | Shows the noise width around the line. |

### Procedure after power-up

1. Let the device **warm up for 15–30 minutes**. Cell, reference and ADC drift most in the first minutes.
2. Set data rate and smoothing as above.
3. Unload the cell, wait briefly until the line is steady, then press **Tare**.
4. If not done yet: [calibrate](#calibration) once.
5. Save with `s`. Tare, factor, smoothing, data rate and output mode are saved.

### WLAN setup

Without a saved network the scale opens the open WLAN **`OpenSmartPress-XXXX`**. Connect to it and the setup page
opens by itself (otherwise `http://192.168.42.1/wifi`): **Search networks**, choose a network, enter the password,
**Save and connect**. Once connected, the hotspot closes after 60 s; the scale is then reachable at
`http://opensmartpress.local` (or the device name you set).

- **Change network:** Settings › **Set up Wi-Fi** (page `/wifi`).
- **Force the hotspot**, e.g. when the old network is gone: hold START and STOPP while switching on. If the
  configured network is not reachable 2 minutes after power-on, it also opens by itself.
- Only the WLAN page is reachable through the hotspot. It has no password – only leave it open for setup.
- 2.4 GHz networks only. Several scales on the same network need different device names.

---

## Setup

### First start-up

At the first start-up the **setup assistant** (`http://opensmartpress.local/setup`) guides you through
everything the press needs. As long as the setup is not completed, the main page opens it by itself; **Later**
closes it for this browser tab. Seating stays locked by the firmware until scale and drive are set up – skipping
the assistant does not bypass that. To run it again (new load cell, other spindle, changed wiring): Settings ›
**Start setup**.

The progress bar at the top shows every step; a tick means done. You can jump back to any step.

| Step | What happens | Safety |
|---|---|---|
| 1 Safety | Read and confirm the notes: hard-wired emergency stop within reach, no cartridge or case in the press, hands out of the area below the ram. | Required for every move in the assistant (per browser tab). |
| 2 WLAN | Shows network, connection and address. "Change WLAN …" opens `/wifi` and comes back. | – |
| 3 Scale | Data rate 2000 SPS (set automatically), tare with the die inserted, test weight (preferably ≥ 5 kg) and **Calibrate**, then remove the weight: the reading must return to about 0 g. **Correct – save** stores tare and factor. The sensitivity in mV/V is checked for plausibility (typically 1–2 mV/V). | Without a calibrated scale the drive does not move at all. |
| 4 Drive | Pulses per motor revolution (DIP switches SW1–4 of the HB808C, control board: 4000), spindle pitch (SFU1605: 5 mm) and gear ratio give the steps per mm. Also: usable stroke (longest move of the stroke calibration), maximum force, ENA and ALM. **Apply and save**. | The maximum force stops every downward move immediately. Without ENA you are asked to confirm. |
| 5 Check drive | Tick the checklist (ram ≥ 15 mm from the upper stop and the die). **Move up 2 mm** and say which way the ram moved – if it went down, the direction is reversed and the test repeated. **Move up 10 mm**, measure the travel with a caliper or ruler and enter it – if it deviates by more than 0.2 mm, the steps per mm are corrected and the test repeated. **Drive checked** confirms (`setup drive ok`). Jog buttons only appear once the direction is known. | Without this confirmation the firmware refuses the stroke calibration and pressing. Changing steps/mm or the direction later resets it. |
| 6 Stroke | Return distance above the die ("Then stop above the die at"), checklist (die inserted, nothing in the press area), **Calibrate stroke**. Shows contact depth and end point; if it fails, a hint explains why (no contact within the stroke, maximum force before contact). | The drive moves down slowly with force monitoring; STOP bar, Esc and the STOP push-button stop it. |
| 7 Done | **Complete setup** (`setup done` + `s`). | – |

**After every power-up** (Seating view): tare with the die inserted, then calibrate the stroke – the drive
position is unknown after switching off. "Calibrate stroke" there asks for confirmation first.

### Developer mode

Settings › **Developer mode** (stored per browser) additionally shows the simulation, the page **Scale & drive**
(`/device`) and the log with the command line. Without it, operators only see what production needs; `/device`
redirects to the settings. Use it for bring-up, troubleshooting and noise measurements.

### Updating the firmware

Settings › **Firmware** shows the installed version. New versions are published as a `.uf2` file under
[GitHub releases](https://github.com/EggCe/OpenSmartPress/releases). Flashing needs no Arduino IDE: drive at rest (safest: driver 24 V off), hold
**BOOTSEL** on the Pico, connect USB, drag the file onto the **RP2350** drive – the Pico restarts by itself.
Batches and settings stay in the flash file system; export important batches beforehand anyway. Details:
[README](README.md#flashing-the-firmware-uf2).

---

## Signal path

### From weight to number

**Load cell** (350 Ω full bridge, 5–10 mV at 50 kg = 1.0–2.0 mV/V × 5 V)
→ **ADS1256** (24 bit, PGA 64, range ±78.125 mV, 1 count = 9.313 nV)
→ **Pico, core 1** (reads every value immediately after the DRDY signal and buffers it)
→ **Pico, core 0** (smoothing, statistics, overload warning, WLAN and USB)
→ **Browser / USB** (scale & drive 50 points per second, main page while seating every single value, over USB every single value)

At 50 kg the signal uses only about one eighth of the ADC range. The rest is headroom so that an overload
can still be measured.

Conversion: `grams = (counts − tare) / factor` and `µV = counts × 0.0093132`.
Tare is the zero point in counts, the factor is counts per gram (most recently about 10.06).

---

## Controls

### Layout of the interface

The main page `http://opensmartpress.local/` has three views (navigation at the top):

- **Seating** – seating curve, result of the last cartridge (class, neck tension, position in the tolerance band,
  batch progress), readiness as a checklist (die tared, stroke calibrated, batch chosen), next case no.,
  START/STOP, load data summary, table of cartridges and details of the selected cartridge.
- **Analysis** – sorting and distribution, "Is sorting worth it?" (indicator ↔ MV, chronograph import), strings,
  trend, batch statistics, load data, compare batches and manage batches.
- **Settings** – setup assistant, seating sequence (paths, speeds, contact, max. force, hold time), evaluation,
  appearance, WLAN and developer mode; in [developer mode](#developer-mode) also simulation, log with command line
  and the way to **Scale & drive** (`/device`).

Terms: press = **cartridge**, session = **batch** (German "Los"), tool = **die**; manufacturer lots of bullets and
cases are called **lot** (German "Charge"). Commands and log keep the technical names (`batch`, `press`). There is no
access protection.

**Colour scheme:** sun/moon at the top right switches between light and dark; Settings › Appearance additionally
offers "System" (follows the device, default). The browser remembers the choice for all pages.

On all pages:

- **STOP bar** – While the drive is moving, a bar with state, position, force and **STOP** appears at the bottom
  centre, even when scrolled further down. The **Esc** key also stops.
- **Feedback** – After pressing a button, the Pico's answer appears at the bottom right for a few seconds
  (yellow = note, red = error). Error messages from the Pico always appear there. Everything also stays in the log.
  These messages come from the firmware and are English in both languages.
- **No connection** – If the Pico does not answer for more than about 1 s, a red bar appears at the top and all
  command buttons except STOP are locked until the connection is back.
- **Reloading while moving** – All pages can be loaded at any time, also during a press (the Pico curve stays
  complete). Only the main page asks before reloading or leaving while the drive is moving, because the browser's
  raw data of the running press would otherwise stay incomplete.
- **Language** – **DE / EN** switches the interface language immediately, without a reload (so also during a
  press). Numbers, dates and the browser's CSV exports follow the language.
- Hovering over underlined terms (e.g. indicators) shows a short explanation.

### Scale & drive (`/device`)

Only in [developer mode](#developer-mode), via Settings › Scale & drive. At the top are the live scale and the measurement settings, below them the
history, the drive, live statistics and the log.

| Control | What it does | Tip |
|---|---|---|
| Data rate | How often the ADC measures per second (2.5 to 30000 SPS). After every change the ADC briefly self-calibrates. | See [Data rate](#data-rate). 2000 SPS for weighing. |
| Display | Unit for the weight display and chart: grams, µV (bridge voltage) or counts (raw value). | µV and counts help with troubleshooting because they do not depend on tare and factor. |
| Window | How many seconds the chart shows (1–600 s). | Short (2–5 s) for fast events, long (60 s and more) for drift. |
| Smoothing | Moving average over the selected time. Applies to the weight display and the green line, not to the statistics. | The display lags by about half the smoothing time. |
| Raw signal | Shows or hides the pale, unsmoothed line. | Off if only the smoothed history matters. |
| Statistics | Over how many seconds the live statistics are calculated. Then a new round begins. | 2–5 s for everyday use, 30–60 s for accurate noise values. |
| Min/max band | Green area between the smallest and largest raw value per chart point (every 20 ms). | If the band suddenly gets wider, a disturbance has been added. |
| Pause | Freezes the displayed history. Measuring continues. | In the frozen history you can still zoom and pan. |
| Y scale | **Auto** adjusts the axis continuously. **Auto with zero** keeps the zero line in view. **Fixed** uses the "from" and "to" values in the selected unit. | In the chart: mouse wheel zooms around the pointer, dragging pans, double-click switches to Auto. With a fixed scale "▲ values above" or "▼ values below" shows that something is cut off. Changing the unit switches the scale to Auto. |
| Tare | Averages for about 2 s and sets this value as the zero point. | Only press with an unloaded, steady cell. |
| Setup | Opens the [setup assistant](#setup) (`/setup`). | – |
| Save | Saves tare, factor, smoothing, data rate and output mode permanently (like `s`). | Without saving, changes only last until restart. |
| Noise test | Measures about 5 s unsmoothed and writes a detailed noise analysis to the log. | Do not touch the cell meanwhile. |
| Noise comparison | Measures at several data rates in turn and outputs a comparison table. | Takes about 25 s. Afterwards the previous data rate is restored. |
| Info | Writes the current device status to the log. | Also shows lost values and the WLAN connection. |
| Cancel job | Cancels tare, calibration or noise test (like STOP, so it also stops the motor). | If nothing is running, it switches the USB output off. |
| Save CSV | Downloads the chart data: time, mean, min, max and smoothed value, 50 rows per second. | The chart holds 50 aggregated points per second, not every single sample. |

---

## Figures

### Live statistics

The statistics use **every single, unsmoothed sample** of the last statistics round,
not the 50 chart points per second. So they show what the ADC really delivers.

- **Mean** – average of all values of the round, in counts, µV and grams.
- **Std. dev. σ** – standard deviation, i.e. the typical noise **of a single sample**. About two thirds
  of all values lie within ±1 σ of the mean. Rises with the data rate because the ADC averages less internally at
  high rates. Therefore not a good measure of reading accuracy on its own.
- **Peak-to-peak** – distance between the smallest and largest value of the round. About 6–7 σ for pure noise;
  much more points to outliers, knocks or interference.
- **σ @10 SPS** – scatter of the means over 0.1 s each. This is **the most important figure for comparing
  data rates**, because it measures the same thing at every rate: how accurate a 0.1 s mean is. It is measured, not
  estimated, so it also contains slow noise and drift. 50 Hz hum drops out because 0.1 s is exactly
  5 mains periods.
- **σ smoothed** – scatter of the smoothed value, i.e. **how steady the weight display is with the selected
  smoothing**. Only appears with smoothing switched on. For purely random noise it falls with the square root of the
  smoothing time: smoothing four times as long halves the noise. Smoothing does not remove slow drift.
- **Effective resolution** – `ENOB = log2(2²⁴ / σ)`, in bits, relative to the full ADC range ±78.125 mV.
  Each additional bit halves the noise.
- **Noise-free** – `log2(2²⁴ / (6.6 × σ))`. 99.9 % of all values lie within ±3.3 σ; that many bits can be read
  practically without flicker. Always about 2.7 bits less than the effective resolution.
- **Relative to rated load** – `50 000 g / σ in grams`: into how many distinguishable steps the range 0–50 kg can be
  divided. More meaningful than the effective resolution, because the cell only uses one eighth of the ADC range.
  The line "After averaging to 10 SPS" calculates the same with σ @10 SPS.
- **Measured rate** – actual data rate from the time stamps. Small deviations from the nominal value (below 0.01 %)
  come from the crystal and are normal.
- **lost** – conversions that were not read. Short gaps occur when saving (`s`), changing the rate
  and reading registers. If the counter rises during normal operation, the data rate is too high for processing.
- **CLIPPED** – the ADC was at its limit. With a load cell this almost always means: broken wire, short circuit
  or missing excitation. Do not use values from this round.

### Status display top right

- **measuring** (green dot): the ADC delivers values. Red means stopped, not initialised or no connection to the Pico.
- **WLAN … dBm**: signal strength. Better than −67 dBm is good, worse than −80 dBm becomes unreliable.
- **lost**: total of all lost values since start-up.
- **job running**: tare, calibration or noise test is active. Other commands are rejected meanwhile.

---

## Data rate

### More values, more noise per value

At a low rate the ADS1256 averages internally over many samples, each value is steady. At a high rate
there are more, but noisier values. What matters is how accurate the result is **after averaging**.
That is what σ @10 SPS shows.

| SPS | σ single value | σ @10 SPS | Suitable for |
|---|--:|--:|---|
| 10–60 | – | – | Long-term measurement with little data. 50 SPS suppresses 50 Hz mains hum particularly well. |
| 100 | 33.0 counts · 2.8 g | 0.75 g | Simple display, little data volume. |
| 500–1000 | 48.8–63.0 counts · 4.2–5.4 g | 0.58–0.49 g | Slow force profiles. |
| 2000 | 78.2 counts · 6.7 g | 0.52 g | **Weighing and calibrating**: as accurate as the higher rates, little load. |
| 3750–7500 | 106.8–143.5 counts · 9.2–12.3 g | 0.42–0.47 g | Fast force profiles, pressing. |
| 15000 | 181.7 counts · 15.6 g | 0.40 g | Very short events (impacts). High load for Pico and WLAN. |
| 30000 | 210.3 counts · 18.1 g | 0.62 g | Only if needed – more noise after averaging, highest load. |

Values from our own measurements (noise comparison with the motor powered and standing still, WLAN on, factor
11.62 counts/g, 3 s each). From 500 to 15000 SPS the noise drops with averaging as for pure random noise (with the
square root of the count); the differences are within the uncertainty of a 3 s run (about ±13 %).
For reliable figures run `nv 10 2000 100 2000 100`.

### Crystal and actual rate

The data rates are named after their value with the 7.68 MHz crystal of the ADS1256 module ("step"). The control
board has an 8 MHz crystal, so every rate is higher by the factor 8 / 7.68 = 1.0417: step 2000 measures at
2083 SPS, 30000 at 31250 SPS. `r` takes the step or the actual rate (`r 2000` = `r 2083`); the display, `i` and
`#CFG` show the actual rate (`#CFG` also `rate_name=` and `clock_hz=`). The mains-hum rejection of the slow steps moves
along: step 50 measures at 52.1 SPS and rejects 50 Hz much less. The crystal is set as `ADS_CLOCK_HZ` in
`src/config.h` (module: 7680000).

---

## Tips

**Static weighing**
- 2000 SPS, smoothing 0.5–1 s.
- Place the weight in the centre. Flat-diaphragm cells react to off-centre loads.
- After placing, wait 2–5 s until the green line is flat.
- For the last digit: smoothing 2 s and watch "σ smoothed".

**Force profiles and pressing**
- 2000–7500 SPS, smoothing off or 0.02–0.05 s, otherwise peaks are flattened.
- Min/max band on: shows peaks even between two chart points.
- Window 2–10 s, use Pause to look at a section.
- Presses: keep the main page open, then the browser gets every single sample (see [Raw data](#raw-data-in-the-browser)).

**Choosing the smoothing**
- Delay ≈ half the smoothing time: at 2 s the display reacts about 1 s later.
- Four times longer smoothing halves random noise.
- Smoothing does not help against drift and creep, only tare and warm-up do.
- Statistics and jobs (tare, calibration) always use raw values.

**Stable readings**
- Let it warm up for 15–30 minutes, then tare.
- Tare again before every measurement series.
- After a large load the cell creeps for a few minutes. Wait briefly before taring.
- Avoid draughts, vibration and temperature changes at the cell.

**Measuring noise**
- Cell unloaded, touch nothing, do not bump the table.
- Measure data rates alternately, e.g. `nv 10 2000 100 2000 100`, so that drift does not penalise one rate.
- Check the WLAN influence: over USB `wifi off`, `nv 5`, then `wifi on`, `nv 5`.

**Setup**
- Shielded load cell cable, shield on J3 pin 5, routed away from the motor cable and the driver.
- Keep green/white (AIN0/AIN1, J3 pins 3/4) twisted up to the terminal.
- "CLIPPED" with an unloaded cell: check the load cell wiring on J3 (broken wire, missing excitation).

> **Overload:** From 50 kg (100 %) a warning appears, from 60 kg (120 %) an alarm, and the LED on the Pico lights up.
> Unload immediately. The limits use the factor; without calibration they are only estimated.

---

## Calibration

### Determining the factor

The easiest way is the **setup assistant** (Settings › Start setup or `/setup`, step "Scale"): it guides
you through tare, calibration with the known weight, a zero check and saving, and shows the new factor with its
sensitivity. If the Seating view says "Scale not calibrated", the link there opens the assistant. Manually or over USB:

1. Data rate 2000 SPS, device warmed up.
2. Unload the cell, wait until steady, **Tare**.
3. Place a known weight in the centre, **preferably 5 kg or more** (10 % of the rated load). Wait about 10 s.
4. Enter the command `k 5000 10000`: weight in grams, then number of values (10000 = 5 s at 2000 SPS).
5. Check the result in the log: a sensitivity of 1.0–2.0 mV/V is plausible, the uncertainty of the factor
   should be below 0.05 %.
6. Save with `s`.

Small weights work, but errors grow up to 50 kg: with 100 g every error is magnified about 500 times.
A factor of 10.06 counts/g corresponds to 0.94 mV/V, just below the cell's specification. Recalibrating with a large,
precisely known weight is worthwhile.

If the change in counts is already known, it can also be set directly: `f <counts / gram>`, e.g. `f 10.06`.

---

## Drive

### Closed-loop stepper motor with HB808C

The Pico outputs step and direction pulses; encoder and control loop are inside the driver. During every
downward move the Pico checks **every single sample** of the load cell and stops the motor within one step
as soon as contact or the maximum force is reached. The motor may always move upwards.

Everything connects to the control board's terminals (pin tables in the [README](README.md#connectors)):

| Terminal | Signal (Pico) | Note |
|---|---|---|
| J2 1–6 | PUL (GP2), DIR (GP3), ENA (GP4) | The board supplies 5 V to PUL+/DIR+/ENA+ and switches PUL−/DIR−/ENA− to GND. A high pin = optocoupler on: `mp inv 0` (default). |
| J2 6 | ENA (recommended) | `mp ena 1` (opto on = motor off). For the emergency stop, a normally closed contact of the contactor goes between ENA− and GND (J2 pin 8), see README. |
| J2 7/8 | ALM (GP5, optional) | alarm output of the driver (ALM+ / ALM−), e.g. on a following error. Activate with `mp alm 1` or `2`. |
| J4 1 | START push-button to GND (GP6) | starts a press (when everything is ready). |
| J4 2 | STOP push-button to GND (GP7) | stops immediately (software). Does not replace an emergency stop. |
| J5 2/3 | encoder EA+ / EB+ (GP10/GP11, troubleshooting only) | each via a voltage divider, 10 kΩ in series, 20 kΩ to GND (the encoder outputs 5 V, the Pico only tolerates 3.3 V); GND (J5 pin 6) to EGND. For the `enc` command, disconnect afterwards. |

### Setting up

1. `mp spmm <value>`: steps per mm = microsteps per revolution × gear ratio / spindle pitch.
   Example: 1600 steps, direct, 5 mm pitch → `mp spmm 320`. The motor does not move before that.
2. Calibrate the scale and set the data rate to 2000 SPS. Without a calibrated factor and below 500 SPS the drive
   does not move.
3. Check the direction: `mot down 1` must move down (clockwise). Otherwise `mp dir 0` or `mp dir 1`.
4. Check the distance: measure `mot down 10` with a caliper, adjust `spmm` if it deviates.
5. Test the stop: move down slowly and press on the cell by hand. The motor must stop immediately.
6. Confirm with `setup drive ok` and save with `s`. Without this confirmation `mot cal` and pressing are refused;
   changing `spmm`, `dir` or `inv` resets it. The [setup assistant](#setup) guides you through steps 1–6.

### Calibrating the stroke (end point)

Starts with the **"Calibrate stroke"** button in the Seating checklist, under Scale & drive or `mot cal`. The tool rests on the
cell, without workpiece. Required after every power-up, because the motor position is unknown then.

1. Slowly down (`vsearch`, default 1 mm/s), at most over the 45 mm stroke.
2. If the load rises by more than `contact` (default 100 g) compared with the value before the move, the
   **tool end point** is reached. It becomes the new zero point.
3. On to the **actual end point**: contact + `over` steps (default 10), or earlier at `fmax`
   (default and upper limit 50 kg).
4. Back to the start position or, with `mp calreturn <mm>` (0–45, default 0 = start position), only to this many
   mm above the tool end point – even higher than the start position, but at most the usable stroke (`mp stroke`).
   The presses then start there; choose the value
   larger than "Seat from" (`approach`), otherwise the approach is skipped. The log shows contact depth, end point, force at the end point and the stiffness in kg/mm.

Without a load rise over the whole stroke, the move aborts with "no contact". On every abort the motor stays at the
abort position; move it up again with `mot up <mm>`.

### Checking the stiffness

The stiffness from the stroke calibration is based on the 10 overtravel steps only. The **"Check stiffness …"**
button under Scale & drive (`/device`, drive card) measures it more accurately: it loads the cell step by step up
to the target force (default 20 kg) and unloads it again. The tool is above the cell, without workpiece. The scale
must be calibrated, data rate at least 500 SPS.

1. If the stroke is not calibrated yet, the dialog asks and runs "Calibrate stroke" first.
2. `fmax` is temporarily set to target force + 10 %: the firmware stops every downward move there, independently of
   the browser. Afterwards the old value applies again (not saved).
3. Move to "Distance" (default 0.1 mm) above the tool end point, measure the zero force.
4. Loading: 0.005 mm steps until contact, then steps large enough to give about "Points" measuring points up to the
   target force. The drive stands still at every point; after "Settle" (default 0.5 s), 0.5 s are averaged.
5. Unloading with the same steps, finally back to the start position.

Result: force-path curve (loading and unloading), **stiffness** in kg/mm (fitted line from 20 % of the peak force,
with R²), **linearity** (largest deviation from the line), **hysteresis** (loading vs. unloading at the same path) –
both in % of the peak force – and **zero return** in g. "Save CSV" downloads the measuring points, **"Use for the
seating page"** stores the loading curve in this browser for the compliance correction (see
[Analysis](#analysis-analysis-card)) and saves the compliance (1 / slope of the line) on the Pico as
[compliance compensation](#compliance-compensation) when seating (`mp compl`, `s`). After a completed check the result and all measuring points are also **saved on
the Pico** (`/steif.json`, the previous check is replaced): AI agents read them via the MCP interface (tool
`measurement_diagnosis`), independently of the browser. STOP (or Esc) halts, unloads the cell and restores `fmax`. Do not close the page during the check.

**Sensor fault:** If the reading is at the ADC's limit (e.g. broken wire, missing bridge excitation) or does not
change at all for 64 values (ADC or SPI hangs), the force is unknown. Then every downward move stops immediately
("sensor fault"), and no new one starts. Moving up with `mot up <mm>` remains possible. The log shows
"SENSOR FAULT" and "Sensor plausible again" as soon as the readings have been
fine for 0.5 s. Not checked in simulation.

> **Force reserve:** A Nema 23 motor on a spindle can push many times the 50 kg rated load.
> The force limit in the Pico is fast, but it is software. Provide a hard-wired emergency stop that disconnects the
> motor supply or ENA, and a mechanical end stop. Make the first moves with a small limit
> (`mp fmax 2000`).

### Parameters

| Name | Meaning | Default |
|---|---|---|
| `spmm` | steps per mm, 0 = locked | 0 |
| `dir` | DIR level for "down" | 1 |
| `inv` | outputs inverted (pin low = optocoupler on; control board: 0) | 0 |
| `ena` | 0 unused, 1 opto on = motor off, 2 opto on = motor on | 0 |
| `alm` | 0 off, 1 alarm on LOW, 2 alarm on HIGH | 0 |
| `vsearch` | speed of contact search and overtravel (mm/s) | 1 |
| `vjog` | speed of jog mode and of the return during calibration (mm/s) | 5 |
| `acc` | acceleration (mm/s²) | 20 |
| `stroke` | maximum search path (mm, at most 45) | 45 |
| `over` | steps after contact (overtravel) | 10 |
| `calreturn` | retract after calibration: mm above the tool end point (at most `stroke`), 0 = back to the start position | 0 |
| `contact` | load change that counts as contact (g) | 100 |
| `fmax` | maximum force, downward move stops immediately (g, at most 50 000) | 50 000 |
| `compl` | compliance compensation when seating (µm/N, 0 = off, at most 50), see [Compliance compensation](#compliance-compensation) | 0 |
| `diestop` | 1 = seat until the die stop is detected, 0 = to the calculated end point; needs `compl`, see [Seating until the die stop](#seating-until-the-die-stop) | 0 |
| `stopforce` | with `diestop 1`: press on by this force (g) after the detected stop; 0 = halt at the detection (also after an update from older firmware) | 9000 |

The step frequency is between 16 Hz and 20 kHz. Microstepping of 1600–3200 per revolution is sufficient with the
closed-loop driver.

---

## Pressing

### Procedure (Seating view)

The seating curve fills the screen on the left; on the right are the result of the last cartridge, readiness and
START/STOP; the cartridge table and details follow below. Analysis and Settings are separate views (navigation at
the top).

1. **Insert the die and tare.** The weight of the die is subtracted.
2. **Calibrate stroke** (without cartridge): the motor moves onto the die, stores the end point (path 0)
   and the actual end point, and returns.
3. **Select or create a batch** ("Batch" button in the header or "Choose batch …": create a new batch named with
   today's date or open one of the last ones). Every cartridge is saved immediately in the active batch.
4. **Insert the cartridge and START** (button or push-button): at approach speed to "Seat from", then at seating
   speed to the calibrated end point (or to the maximum force), hold time, back to the start at return speed. If a
   case number is entered, it is shown on the START button. With [compliance compensation](#compliance-compensation)
   the end point lies deeper by the frame deflection at the seating force.

If something is missing, START is locked; the reason is shown below the button and the open items of the checklist
are not ticked. At the first start-up the [setup assistant](#setup) walks through everything once.

### Chart and indicators

Each press appears as a **force over path** curve; all presses of the session are overlaid. The path counts
from the tool end point: the workpiece is therefore touched at a negative path. Clicking a curve or a
table row shows its indicators and the deviation from the session mean.

**Axes …** (above the chart) sets path and force separately:

| Setting | Auto | Fixed |
|---|---|---|
| Range | fits the curves shown (as before) | "from" and "to", path in mm, force in the selected force unit |
| Grid | spacing of the grid lines chosen automatically (about 8 or 5 divisions) | fixed spacing, e.g. 0.05 mm (one period of the drive ripple) or 5 N |

With a fixed grid only round values are labelled and the other lines are faint; a grid that is too fine for the
chart width is coarsened automatically; below the fields the dialog shows which range and grid are actually
drawn. Numbers may be entered with a comma or a point. The fixed path range applies per path reference (from contact / from tool
end point); when the force unit changes, the force range is converted and the force grid switches to Auto. Mouse
wheel (zoom) and dragging (pan) still work, a double click returns to the setting. The button is highlighted while
anything is not on Auto; the browser remembers the setting.

Status **completed** means: the press ran to the end without an abort. This is **not** a good/bad statement
about the part – check indicators, suspected crack and trend for that.

- **Peak force** – largest force of the press and the path at which it occurred.
- **Final force** – mean of the last approx. 10 ms at the end point; with a hold time also the force at the end of
  the hold time.
- **Contact, press depth** – contact: first sample above the contact threshold (`mp contact`). Press depth: path from
  contact to the end point.
- **σ, range** – standard deviation and max − min of all force values from contact to the end point. The
  session statistics additionally show n, mean, median, SD (σ), SD in %, MAD, min, max and ES (range) of every
  indicator over all valid presses – the measure of uniformity.
- **Press work** – area under the curve from contact (force × path) in joules.

### Curve resolution

The Pico always calculates the indicators above exactly from **all** samples. There are two sources for the curve:

| Source | Resolution | Where stored |
|---|---|---|
| Pico curve | at most 1984 path segments over the press path (approach point to end point, at most 45 mm, default 5 mm), force averaged per segment, 0.02 N steps. Example: 5 mm press path at 320 steps/mm → 1 step = 3.125 µm per point. | Pico flash (always) |
| Raw data | **every single sample** with time (4 µs), position (1 motor step) and force (1 count ≈ 0.001 N), including the hold time. The curve has one point per motor step (e.g. 1/800 mm = 1.25 µm). | in the browser (IndexedDB) |

Finer than one motor step is not possible, because the Pico only knows the steps it outputs (the encoder stays in the
driver). The force is limited by noise (σ ≈ 0.066 N per single value at 2000 SPS, 0.12 N at 7500 SPS), not by the
24 bits of the ADC.

#### Raw data in the browser

As long as the main page is open, the browser fetches the new samples from the Pico every 100 ms during the press
(buffer in the Pico: 16384 values, i.e. about 8 s at 2000 SPS). After saving it stores them under session and
press number in the IndexedDB. The Pico does no extra calculation for this; the curve from each motor step, the
analysis and the export run in the browser.

- Presses with raw data are marked **R** in the table. The details show "Raw data CSV": time, path,
  force and phase of every sample.
- Raw data only exists in the browser that was open during the press. If it is missing (page closed, WLAN gap longer
  than the buffer), the page automatically uses the Pico curve.
- The main page smooths both sources for display and analysis with a moving average over **0.05 mm** of path.
  That is exactly one period of the drive's force ripple (40 steps at 800 steps/mm = 1/100 revolution of the 5 mm
  screw), which averages out this way. Session statistics and trend stay comparable, and the positions (e.g. path
  of the joining force) become more precise with raw data. The Pico's indicators (Fmax, Fmean, …) and the raw data
  CSV stay unsmoothed.
- Clearing browser data also removes the raw data. Save important presses as "Raw data CSV".

### Analysis ("Analysis" card)

Calculated in the browser from the stored curves; windows and thresholds are adjustable and apply to all
presses. **Joining depth** = path from contact to the end point minus "Exclude end stop".

- **Path from contact** – curves aligned at the contact point: differences in tube length and insertion height
  disappear, you compare the material.
- **Joining force** – largest force up to the end stop – the force of the joint, not of the tool.
- **Insertion peak** – first local maximum in the first 40 % of the joining depth (chamfer, expansion begins).
  Indicates chamfer, burr and diameter.
- **Plateau line** – linear regression in the plateau window. **Slope** (force per mm) ≈ coefficient of friction ×
  surface pressure × circumference; **intercept** = base force of the expansion; **smoothness** = scatter around the
  line (stick-slip, beginning cold welding). Plus the work in the plateau window.
- **Force drop, suspected crack** – largest force decrease within the set distance in the joining range. From the
  threshold (default 5 % within 0.05 mm) the press is marked as suspected crack – typical for a thin-walled tube
  bursting open.
- **Path windows** – force at fixed paths from contact (default 1, 2, 3, 4 mm), basis for later OK/NOK windows.
- **Trend** – an indicator over the press number with mean and ±3σ. A slow rise of the plateau force or the
  smoothness value points to wear or decreasing lubrication.
- **Subtract compliance** – under load the frame, screw, tool and load cell deflect; the measured path contains this
  deflection (e.g. 0.9 mm at 20 kg). With the checkbox the page subtracts the deflection at each curve point's force
  from its path (path − d(F)); curves, paths, joining depth, slope and plateau work then show the workpiece only.
  d(F) comes from the loading curve of the [stiffness check](#checking-the-stiffness) ("Use for the seating page" or
  "Load stiffness CSV …"), so it is correct for a non-linear stiffness too; beyond the measured peak force it is
  extrapolated with the slope of the upper third – better check up to the highest press force. The curve stays in
  the browser (localStorage); Pico values (work, `/batch/export`) stay uncorrected. Measure again after changes to
  the frame or tool.

"Analysis as CSV" exports all indicators and the statistics in the selected force unit.
The force unit (N, kg or lbs) can be selected above the chart and under Settings › Appearance; it also applies to the CSV export.
Data is always stored in N.

### Reloading: seating bullets

When seating bullets, the force is a measure of **neck tension**. If it varies, the muzzle velocity (MV) varies and
with it the vertical position of the shots at long range. The evaluation offers:

- **Mean plateau force** – mean force in the plateau window (default 20–80 % of the joining depth): the force in the
  neck without entry and without compression. Default sorting value.
- **Insertion peak** – for seating, the breakaway force. It rises when sized cases sit for a long time (carbon,
  "cold welding" in the neck); a trend over the session shows it.
- **Compression** – if the force after the plateau window rises above the extended plateau line by more than
  "Compression from" (default 5 %) until the end, this counts as compression (compressed powder). Shown are
  **compression onset** (path from contact) and **compression force** (force above the line at the end, 0 = none).
  The plateau window has to end before the compression; otherwise reduce "Plateau to".
- **Force relaxation during hold** – with a hold time: what percentage of the end force is lost while holding.
- **Frame compliance** ("Analysis" card, µm/N, 0 = off) – frame, die and load cell yield under load; the drive moves
  to a position, so the tool ends up compliance × end force less deep. To measure: press against a rigid block
  without a workpiece, compliance = 1000 / plateau slope [N/mm]. With a value ≠ 0, **deflection at end** and
  **pressing depth corrected** appear.

**Sorting** (card next to the distribution): choose the value, reference **session median** (from 3 valid presses) or
**fixed target value**, plus the limits for class A and B in ± % of the reference. Every valid press gets **A**, **B**
or **reject** (outside B or suspected crack). The result of the latest press is shown large in the procedure below
the live force, with the deviation in %, lot progress ("Lot: 37 of 50", lot size from the load data) and the class
counters. On a reject or abort the browser beeps (can be switched off; only allowed after a click on the page).
Table, trend (dotted limit lines, colour = class) and the **distribution** histogram show the classes. The session
statistics show **Cpk** of the value against the class B limits (from 1.33 hardly any round falls outside class B).
The limits apply to the whole session and are stored on the Pico.

**Case numbers:** below START there is "Next case no.". If it is filled in, the next valid press gets this number,
then it is incremented (07 → 08, A12 → A13); aborts don't use up a number. Empty = off. The number can be changed in
the press details. The browser that is open while pressing does the assignment.

**Per-round data** (press details, group "Round"): case no., **MV**, **CBTO measured**, **flyer** (off the group on
target) and a remark. MV and CBTO then appear as values in statistics, trend and comparison.

**Load data** (card under "Management"): cartridge, bullet and lot, case and lot, number of firings, annealed since
last firing, neck bushing/expander mandrel, seating die, CBTO target, powder, charge, primer, date the cases were
sized, lot size, remark. They belong to the active session.

**Strings:** sorting value (and MV) per N valid presses (default 10, e.g. 20 for a relay): mean, SD, ES and classes
per string.

**Import chronograph …** ("Value and muzzle velocity" card): choose a CSV file or paste text (Garmin Xero, LabRadar or
your own list with comma, semicolon or tab). The page detects the velocity column and the unit (m/s or fps, can be
changed) and assigns the shots **in order** to the valid presses from the chosen number – so fire the rounds in the
order they were pressed. A row without a velocity skips one press. Stored in m/s, shown in the selected unit.

**Value and muzzle velocity:** scatter plot value ↔ MV with regression line, **r**, **R²** and slope (MV change per
force unit), plus the SD of MV over all rounds, class A only and A+B. If the SD of class A is clearly smaller than
that of all rounds, sorting pays off; if r is close to 0, MV hardly depends on the seating force for this lot.
Flyers have a red ring.

**Compare sessions** (card below "Sessions"): load a second session, e.g. annealed vs. not annealed or two neck
bushings. The card shows the mean curves of both sessions (band ±1 SD), per value mean ± SD, ES and n, the difference
of the means, **p** of the Welch t-test (means), the SD ratio and **p** of the F-test (spread); p below 0.05 is
highlighted. Below that the load data side by side with differences marked.

**Storage:** load data, sorting, next case number and the per-round data are stored on the Pico in
`/s/<id>/zusatz.json` (at most 16 KB, enough for a few hundred rounds with all data). The browser saves changes after
about a second, only while the drive is stopped; until then the card header shows "not saved yet …". They are part of
the session's JSON export (`batch.extra`) and of "Analysis as CSV". If two browsers change data at the same time,
the last saved state wins; another browser sees changes after reloading the page.

### Settings

Pressing and recording start at "Seat from" above the calibrated tool end point, at most **45 mm** (largest
stroke, `PRESS_PATH_MAX_MM` in `src/config.h`); above that the drive moves at approach speed.

`mp approach <mm>` (0–45, default 5): from this many mm above the tool end point, pressing happens at press speed;
choose slightly higher than the top edge of the workpiece. The 1984 points of the Pico curve are spread over this
path: about 2.5 µm apart at 5 mm, 5.0 µm at 10 mm, 10.1 µm at 20 mm, 22.7 µm at 45 mm (rounded up to whole motor
steps) – set it as tightly as possible. The raw data in the browser has one point per motor step regardless; a long press path takes
correspondingly longer (one second per mm at 1 mm/s).
`mp vpress <mm/s>`: press speed. `mp hold <ms>`: hold time at the end point.
`mp vapproach <mm/s>` (0.1–50, default 3): approach from the start position to the approach point.
`mp vreturn <mm/s>` (0.1–50, default 3): return after pressing. Then `s`.

Under Settings these values are in the **Seating sequence** card, in three groups:

| Group | Fields (command) |
|---|---|
| Path | Seat from (`mp approach`), Retract after calibration (`mp calreturn`) – both in mm above the end point; Compliance compensation (`mp compl`) in µm/N; Seat until the die stop (`mp diestop`); Press on at the stop (`mp stopforce`) |
| Speed | Rapid to the cartridge (`mp vapproach`), Seating speed (`mp vpress`), Return (`mp vreturn`) in mm/s |
| Force and time | Contact at (`mp contact`), Max. force (`mp fmax`) in the selected force unit (the Pico calculates in grams), Hold time (`mp hold`) in ms |

### Compliance compensation

Frame, spindle, load cell and die spring back under the seating force: at 2.6 µm/N and 250 N by 0.65 mm. The
stroke calibration finds the die end point at a small force; driving to the same motor position, a cartridge with
a high seating force therefore stays short by (force − force at calibration) × compliance, and the seating depth
follows the seating force. With `mp compl <µm/N>` (field "Compliance compensation", set automatically by "Use for
the seating page" of the [stiffness check](#checking-the-stiffness)) the firmware recalculates the end point for
every measured value: seating ends where motor position − (force − force at calibration) × compliance reaches the
calibrated end point, i.e. at the same real position of the press head as during calibration. If the press head
sits on a die stop before that, the force rises as steeply as on the frame and seating ends with "Die stop reached":
from 0.5 mm before the end point, at 70 % of the frame stiffness over 0.08 mm. The maximum force still stops every move. The curve
keeps the motor path, so with compensation it ends beyond 0 (positive path); "Subtract compliance" under Settings › Analysis shows
the real path. `over` (overtravel of the calibration) can stay at the default of 10 steps. 0 = off (seating to the
calibrated motor position as before).

### Seating until the die stop

With a hand die whose cap comes to rest on the die body, the die itself sets the seating depth: pressing further only
raises the force. For such dies switch on "Seat until the die stop" (`mp diestop 1`, then `s`). The press then does not
stop at the calculated end point but goes on until the die stop is detected, at most 0.5 mm beyond the end point. It
needs the compliance compensation (`mp compl`, value from the stiffness check, typically 2.6–3.0 µm/N); without it
START stays locked. A value that is too high makes the detection more sensitive and can cause false alarms.

If the press ends without a detected stop (reserve travel used up or maximum force), the cartridge is marked
**"Not seated"** and does not count in the statistics. Check it by hand. Pressing it again is no proof: the bullet is
already stuck, so the force rises as steeply as on the die stop.

Touching the stop is not enough for the cap to sit firmly. After the detection (about 20 N above the seating force) the
press therefore goes on by **"Press on at the stop"** (`mp stopforce <g>`, default 9000 g ≈ 88 N), holds and returns. If
the force stops rising steeply meanwhile, the bullet had only been stuck and the search for the stop goes on. `fmax` must
be above seating force + 20 N + this force; if the maximum force comes first, the log says so. The analysis leaves out the
steep rise at the stop by itself, even if it is longer than "Exclude end stop".

Do not use this mode for dies without a mechanical stop: there the bullet would be seated up to 0.5 mm too deep.

Changed fields are marked yellow, values outside the allowed range red ("Apply" is then disabled). "Apply" (or
Enter in the field) sends only the changed values, "Discard" resets them to the Pico's values. "Save to flash"
applies pending changes and saves permanently (`s`). If the retract position is below "Seat from", the card points
this out.

### Simulation without motor

`sim on` or the switch under Settings › Simulation ([developer mode](#developer-mode)): the force is calculated from the position – virtual tool
below the current position, per press a workpiece with a random peak force. ADC and cell must be
connected, `mp spmm` set. Then calibrate the stroke and press. Simulated presses are marked;
after a restart the simulation is off. While it runs, an orange bar with "End simulation" appears at the top
of the main page.

The **"Parameters …"** button next to the switch opens the simulation window (or `sim par` / `sim <name> <value>`):

| Field | Command | Default | Meaning |
|---|---|---|---|
| Press speed | `mp vpress <mm/s>` | 1 | as in the press parameters |
| Tool distance | `sim tool <mm>` | 15 | virtual tool this far below the position when switching on (= stroke to the tool); changing it resets the tool, then calibrate the stroke |
| Joining path | `sim path <mm>` | 3 | height of the workpiece above the tool (at most 45 mm, at most 98 % of the approach point) |
| Peak force from / to | `sim fmin <g>` / `sim fmax <g>` | 25 / 35 kg | random peak force per press (in kg in the window) |
| Noise | `sim noise <g>` | 30 | noise ± in grams |
| Crack rate | `sim crack <%>` | 8.3 | share of presses with a simulated crack (force drop 15 %) |
| Insertion peak | `sim peak <%>` | 12 | bump at the chamfer in % of the peak force, 0 = none |

The Pico only keeps the values until restart. The browser remembers the last applied values and sends them again
when the simulation is switched on. The window also shows how long a press takes and how many
samples it delivers.

### Sessions

The Pico's flash has room for about 200 presses. Sessions can be downloaded as CSV (for Excel: semicolon,
decimal comma, German headers) or JSON. Then delete old sessions.

**Saving and restoring a batch:** "Archive" in the batch list downloads the batch as `batch_NNNN.wza` – lossless,
with all curves, indicators, load data, case/MV/CBTO entries and deleted numbers. Then delete the batch to free
space. **Import batch archive …** loads the file back (also onto another Pico); the batch gets its old number if it
is free, otherwise the next free one, and the active batch stays active. Import works only at standstill and checks
the free storage first; if the file is damaged or the connection drops, nothing half-finished is stored. The raw
per-step data lives only in the browser (IndexedDB) and is not part of the archive – after an import the analysis
shows the Pico curve.

**Additional data from the range:** **Import additional data …** reads the file `batch_NNNN_extra.json` of the
smartphone companion (see below) and takes MV, flyers, remarks, case numbers and load data
into their batch – found by its creation time, even if the batch got a new number through an archive import.
Only what was changed in the companion is taken over; entries made on the Pico in the meantime stay. If a field
was changed differently on both sides, the dialog lists it and you choose whether the file or the Pico wins.

**Companion on the smartphone (range):** open `https://eggce.github.io/OpenSmartPress/` on the phone (Android:
"Install app"; iPhone: Share → "Add to Home Screen") – after that it works without network. At home, tap
"Archive" in the batch list on the phone and load the `.wza` with **Open batch …** in the companion. At the range
the companion opens in the **Range** view: one cartridge at a time with its class and curve; type the MV and press
Enter to save it and jump to the next cartridge, tap **Flyer** for a shot away from the group, add a remark. The
order can follow cartridge number, case number or class (A first), optionally only cartridges without MV. Below:
velocity per class (does sorting pay off?), range data (date, place, rifle, distance, temperature, air pressure,
wind) and groups (cartridges e.g. `1-5`, group size in mm → MOA, MV spread and classes of the group). The chronograph
import works there too; curves, sorting and statistics work as on the Pico. Back home: **Export additional data** (share menu or download), then on the press page
**Import additional data …**. Opening the same batch again later (e.g. with more cartridges) keeps the entries
made in the companion. Details: `companion/README.md`.

**Delete a single press:** select the press, click "Delete cartridge" under "Management" in the details and
confirm (or `batch delpress <no> yes` for the active session). The press then no longer appears in the chart, table,
statistics, trend and export, its raw data in the browser is removed and its flash block is freed. The number stays
taken (the next press does not get the same number), so numbers in exported files remain unique. Deleting only
works at standstill and cannot be undone.

> The force limit stops the motor quickly, but does not replace a protective device (emergency stop, guard,
> two-hand control).

---

## Commands

Enter in the field below the log or in the serial monitor (line ending "New Line"). A decimal comma also works.
The German commands of earlier firmware no longer work, see the
[glossary](docs/glossary.md#commands-of-earlier-firmware).

| Command | Function |
|---|---|
| `t [n]` | tare from n values (default about 2 s) |
| `k <g> [n]` | calibrate with a known weight in grams |
| `f <c/g>` | set the factor directly (counts per gram) |
| `r <sps>` | data rate (step, with 8 MHz crystal × 1.0417, see [crystal](#crystal-and-actual-rate)): 2.5 5 10 15 25 30 50 60 100 500 1000 2000 3750 7500 15000 30000 |
| `fl <s>` | smoothing in seconds (0–60, `fl 0` or `fl off` = none) |
| `ws <s>` | duration of the live statistics (0.5–60 s) |
| `n [n]` | noise analysis over n values (default about 5 s) |
| `nv [s] [sps …]` | noise comparison of several data rates, s seconds each |
| `s` | save settings permanently |
| `i` | show status |
| `m <0..4>` | USB output: 0 off, 1 readable, 2 CSV, 3 plotter, 4 binary |
| `cfg` | send the `#CFG` line (conversion values) |
| `mot` | drive: status, position, last calibration |
| `mot cal` | calibrate stroke (end point calibration, after every power-up) |
| `mot down\|up <mm>` | jog mode (down / up); `mot s <n>` = n steps (+ down) |
| `mot zero\|on\|off` | set position 0, motor current on / off |
| `mot stop` | stop (also `x`, Esc in the browser, STOP push-button) |
| `mp [name value]` | show or set drive and press parameters (e.g. `approach`, `vpress`, `hold`) |
| `setup` | state of the setup; `setup drive ok` = drive checked (required for `mot cal` and pressing), `setup done` = complete, `setup reset` = reset (then `s`) |
| `press` / `press x` | start a press (like the START push-button) / abort |
| `sim [on\|off]` | simulation without motor (force calculated from the position) |
| `sim par` / `sim <name> <value>` | show / set simulation parameters: `tool path fmin fmax noise crack peak` |
| `batch` | show sessions; `batch new <name>`, `batch select <no>`, `batch close`, `batch delete <no> yes` |
| `batch delpress <no> yes` | delete press `<no>` of the active session (the number is not reused) |
| `enc` | encoder test: counts EA/EB on GP10/GP11. Turn the shaft by hand exactly 1 revolution: counts = 4 × line count. During `mot s <n>`, "counts/motor step" shows whether encoder and driver setting match. `enc 0` = zero the counter, `enc off` = stop |
| `wifi [on\|off]` | WLAN status or switch on/off (on again only over USB) |
| `wifi ssid <SSID>`, `wifi pw <password>`, `wifi name <name>`, `wifi ok` | set WLAN credentials over USB: prepare, then save and connect with `wifi ok` (case-sensitive) |
| `wifi hotspot [off]` | open or close the setup hotspot |
| `wifi forget yes` | delete the WLAN credentials, open the hotspot |
| `wd` | watchdog status, reason for the last restart and highest stack usage of both cores (`wd test 0\|1` hangs a core for a test and triggers a restart) |
| `c` | ADC self-calibration (offset and gain) |
| `d` | show ADS1256 registers |
| `init` | restart the ADS1256 |
| `x` | stop the drive or cancel the running job |
| `w yes` | factory settings (deletes tare and calibration) |
| `h` | help in the log |
