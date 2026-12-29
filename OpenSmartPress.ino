/*
 * OpenSmartPress.ino
 * Firmware for a 50 kg load cell on an ADS1256 with a Raspberry Pi Pico 2 W / WH (RP2350)
 * and a force-monitored stepper drive (HB808C)
 *
 * Environment: Arduino IDE, core "Raspberry Pi Pico/RP2040/RP2350" (Earle Philhower),
 *              board "Raspberry Pi Pico 2W", CPU Architecture "ARM",
 *              Flash Size "4MB (Sketch: 2MB, FS: 2MB)".
 *              Pins and limits: src/config.h
 *
 * Split between the two cores:
 *   Core 1: everything on the ADS1256 (DRDY interrupt, SPI, init, data rate, calibration) and
 *           the drive (PWM steps, ramps, force monitoring in the ADC interrupt).
 *           Core 0 sends ADC jobs through a mailbox (src/adc.cpp) and waits.
 *   Core 0: processing (filter, monitoring, jobs), USB, WLAN and web UI.
 *           (According to arduino-pico, WLAN code without FreeRTOS may only run on core 0.)
 *   Samples travel from core 1 to core 0 through the driver's ring buffer.
 *
 * Modules (src/):
 *   config.h          pins, reference, rated load, limits
 *   adc               ADS1256 object, mailbox core 0 -> core 1, init, data rate
 *   processing        fetch samples, monitoring, DRDY timeout
 *   filter            smoothing (moving average over a time span)
 *   jobs              tare, calibration, noise analysis, noise comparison
 *   usb_output        output modes (readable, CSV, plotter, binary), #CFG line
 *   commands          commands from the serial monitor and the web UI
 *   motor             drive on core 0: parameters, checks, messages
 *   settings          flash storage (tare, factor, drive)
 *   message           messages to USB and the web log
 *   watchdog          hardware watchdog for core 0, heartbeat of core 1
 *   press             press process: start, force-path curve, statistics
 *   batches           batches and presses in flash (LittleFS)
 *   web/              WLAN, web server, live data, pages (HTML/CSS)
 *   drivers/          ADS1256 and drive (HB808C)
 *
 * Operation:
 *   - Serial monitor, line ending "Newline". Command "h" shows the help.
 *   - Web UI: http://opensmartpress.local or the IP from the serial monitor.
 *     WLAN setup: without credentials the device opens the hotspot "OpenSmartPress-XXXX" with the
 *     page /wifi (also: hold START + STOP while switching on). For development, defaults can be
 *     put into wifi_credentials.h (template: wifi_credentials.example.h).
 *   Data formats (USB and HTTP): see README.md.
 */
#include <Arduino.h>
#include "src/config.h"
#include "src/message.h"
#include "src/checksum.h"
#include "src/settings.h"
#include "src/adc.h"
#include "src/processing.h"
#include "src/jobs.h"
#include "src/usb_output.h"
#include "src/commands.h"
#include "src/motor.h"
#include "src/web/wifi_manager.h"
#include "src/web/webserver.h"
#include "src/watchdog.h"
#include "src/press.h"
#include "src/batches.h"
#include "src/drivers/Drive.h"
#include "src/encoder.h"
#include "src/version.h"

// Core 1 gets its own 8 KB stack (instead of 4 KB shared with core 0)
bool core1_separate_stack = true;

// ===========================================================================
// Core 0
// ===========================================================================
void setup() {
  markStack();               // first: mark the free stack (high-water mark, 'wd')
  Serial.begin(115200);            // USB CDC: baud rate has no meaning
  uint32_t start = millis();
  while (!Serial && millis() - start < 3000) { }   // wait briefly for the serial monitor

  pinMode(LED_BUILTIN, OUTPUT);
  digitalWrite(LED_BUILTIN, LOW);
  crc8Init();

  msg.println();
  msg.println(F("# ================================================="));
  msg.println(F("#  OpenSmartPress: ADS1256 + Raspberry Pi Pico 2 W"));
  msg.printf("#  Firmware %s (%s)\n", FW_VERSION, fwDate());
  msg.println(F("# ================================================="));

  batchesStart();              // file system (LittleFS) with the batches
  settingsStart();          // settings and drive parameters (LittleFS, else EEPROM)

  // Every sample also goes to the drive's force monitoring, inside the interrupt
  adcStart(drive::sampleIsr);
  driveSend(drive::CommandType::PARAM, 0);

  // START and STOP held while switching on (buttons to GND) -> WLAN setup hotspot.
  // Pull-ups as in drive::init() (same setting, in case core 1 has not got that far yet).
  pinMode(PIN_BUTTON_START, INPUT_PULLUP);
  pinMode(PIN_BUTTON_STOP, INPUT_PULLUP);
  delay(2);
  const bool wifiConfigure = !digitalRead(PIN_BUTTON_START) && !digitalRead(PIN_BUTTON_STOP);

  webserverStart();
  wifiStart(wifiConfigure);

  watchdogStart();               // from here on: restart if a core hangs

  msg.println(F("# Command 'h' shows the help."));
  if (cfg.mode == MODE_CSV) Serial.println(F("seq,t_us,raw"));
}

void loop() {
  watchdogFeed();              // only while core 1 is alive too
  if (compareDue()) compareStep();   // before the commands, so that no command gets in between
  readSerial();

  if (wifiOn) webserverHandle();
  wifiStep();

  pressStep();                 // process the samples of the running press (force over path)
  driveEvents();             // messages from core 1 (move, calibration, press, button, alarm)
  fetchSamples();
  encoderStep();                  // test command 'enc': report the encoder count
}

// ===========================================================================
// Core 1
// ===========================================================================
void setup1() {
  markStack();               // core 1's own 8 KB stack
  // Drive on core 1 (PWM interrupt here); it does not move without 'mp spmm'.
  // Core 0 initialises the ADS1256 through a job as soon as it is ready.
  drive::init(PIN_MOT_PUL, PIN_MOT_DIR, PIN_MOT_ENA, PIN_MOT_ALM, PIN_BUTTON_START, PIN_BUTTON_STOP);
}

void loop1() {
  watchdogHeartbeat();            // sign of life for core 0
  drive::step();              // ramps, sequence, buttons, alarm (returns immediately)
  adcCore1Step();               // handle a pending ADC job from core 0
  encoderCore1Step();             // test command 'enc': poll the encoder pins (only if active)
}
