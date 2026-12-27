/*
 * OpenSmartPress.ino
 * Testsoftware für eine 50-kg-Wägezelle am ADS1256 mit Raspberry Pi Pico 2 W / WH (RP2350)
 * und kraftüberwachtem Schrittmotor-Antrieb (HB808C)
 *
 * Umgebung: Arduino IDE, Core "Raspberry Pi Pico/RP2040/RP2350" (Earle Philhower),
 *           Board "Raspberry Pi Pico 2W", CPU Architecture "ARM",
 *           Flash Size "4MB (Sketch: 2MB, FS: 2MB)".
 *           Pins und Grenzwerte: src/konfig.h
 *
 * Aufteilung auf die beiden Kerne:
 *   Kern 1: ADS1256 komplett (DRDY-Interrupt, SPI, Init, Datenrate, Kalibrierung) und
 *           der Antrieb (PWM-Schritte, Rampen, Kraftüberwachung im ADC-Interrupt).
 *           Kern 0 schickt ADC-Aufträge über ein Postfach (src/adc.cpp) und wartet.
 *   Kern 0: Verarbeitung (Filter, Überwachung, Aufträge), USB, WLAN und Weboberfläche.
 *           (Laut arduino-pico darf WLAN-Code ohne FreeRTOS nur auf Kern 0 laufen.)
 *   Die Messwerte laufen über den Ringpuffer des Treibers von Kern 1 zu Kern 0.
 *
 * Module (src/):
 *   konfig.h          Pins, Referenz, Nennlast, Grenzwerte
 *   adc               ADS1256-Objekt, Postfach Kern 0 -> Kern 1, Init, Datenrate
 *   verarbeitung      Messwerte abholen, Überwachung, DRDY-Timeout
 *   filter            Glättung (gleitender Mittelwert über eine Zeit)
 *   auftraege         Tara, Kalibrierung, Rauschanalyse, Rauschvergleich
 *   usb_ausgabe       Ausgabemodi (lesbar, CSV, Plotter, binär), #CFG-Zeile
 *   befehle           Befehle aus seriellem Monitor und Weboberfläche
 *   motor             Antrieb auf Kern 0: Parameter, Prüfungen, Meldungen
 *   einstellungen     Flash-Speicher (Tara, Faktor, Antrieb)
 *   meldung           Meldungen an USB und Web-Log
 *   watchdog          Hardware-Watchdog für Kern 0, Herzschlag von Kern 1
 *   presse            Pressvorgang: Start, Kraft-Weg-Kurve, Kennwerte
 *   sitzungen         Sitzungen und Pressungen im Flash (LittleFS)
 *   web/              WLAN, Webserver, Live-Daten, Seiten (HTML/CSS)
 *   treiber/          ADS1256 und Antrieb (HB808C)
 *
 * Bedienung:
 *   - Serieller Monitor, Zeilenende "Neue Zeile". Befehl "h" zeigt die Hilfe.
 *   - Weboberfläche: http://opensmartpress.local oder die IP aus dem seriellen Monitor.
 *     WLAN einrichten: ohne Zugangsdaten öffnet die Waage den Hotspot "OpenSmartPress-XXXX" mit der
 *     Seite /wlan (auch: START + STOPP beim Einschalten gedrückt halten). Für die Entwicklung
 *     optional Vorgabewerte in wlan_zugang.h (Vorlage: wlan_zugang.beispiel.h).
 *   Datenformate (USB und HTTP): siehe README.md.
 */
#include <Arduino.h>
#include "src/konfig.h"
#include "src/meldung.h"
#include "src/pruefsumme.h"
#include "src/einstellungen.h"
#include "src/adc.h"
#include "src/verarbeitung.h"
#include "src/auftraege.h"
#include "src/usb_ausgabe.h"
#include "src/befehle.h"
#include "src/motor.h"
#include "src/web/wlan.h"
#include "src/web/webserver.h"
#include "src/watchdog.h"
#include "src/presse.h"
#include "src/sitzungen.h"
#include "src/treiber/Antrieb.h"
#include "src/geber.h"
#include "src/version.h"

// Kern 1 bekommt einen eigenen 8-KB-Stack (statt 4 KB geteilt mit Kern 0)
bool core1_separate_stack = true;

// ===========================================================================
// Kern 0
// ===========================================================================
void setup() {
  markStack();               // zuerst: freien Stapel markieren (Hochwassermarke, 'wd')
  Serial.begin(115200);            // USB-CDC: Baudrate ohne Bedeutung
  uint32_t start = millis();
  while (!Serial && millis() - start < 3000) { }   // kurz auf den seriellen Monitor warten

  pinMode(LED_BUILTIN, OUTPUT);
  digitalWrite(LED_BUILTIN, LOW);
  crc8Init();

  msg.println();
  msg.println(F("# ================================================="));
  msg.println(F("#  OpenSmartPress: ADS1256 + Raspberry Pi Pico 2 W"));
  msg.printf("#  Firmware %s (%s)\n", FW_VERSION, fwDate());
  msg.println(F("# ================================================="));

  batchesStart();              // Dateisystem (LittleFS) mit den Sitzungen
  settingsStart();          // Einstellungen und Antrieb-Parameter (LittleFS, sonst EEPROM)

  // Jeder Messwert geht im Interrupt auch an die Kraftüberwachung des Antriebs
  adcStart(drive::sampleIsr);
  driveSend(drive::CommandType::PARAM, 0);

  // START und STOPP beim Einschalten gedrückt (Taster gegen GND) -> WLAN-Einrichtungs-Hotspot.
  // Pull-ups wie in antrieb::init() (gleiche Einstellung, falls Kern 1 noch nicht so weit ist).
  pinMode(PIN_BUTTON_START, INPUT_PULLUP);
  pinMode(PIN_BUTTON_STOP, INPUT_PULLUP);
  delay(2);
  const bool wifiConfigure = !digitalRead(PIN_BUTTON_START) && !digitalRead(PIN_BUTTON_STOP);

  webserverStart();
  wifiStart(wifiConfigure);

  watchdogStart();               // ab hier: Neustart, wenn ein Kern hängt

  msg.println(F("# Befehl 'h' zeigt die Hilfe."));
  if (cfg.mode == MODE_CSV) Serial.println(F("seq,t_us,roh"));
}

void loop() {
  watchdogFeed();              // nur solange auch Kern 1 lebt
  if (compareDue()) compareStep();   // vor den Befehlen, damit kein Befehl dazwischenfunkt
  readSerial();

  if (wifiOn) webserverHandle();
  wifiStep();

  pressStep();                 // Proben der laufenden Pressung (Kraft über Weg) verarbeiten
  driveEvents();             // Meldungen von Kern 1 (Fahrt, Kalibrierung, Pressung, Taster, Alarm)
  fetchSamples();
  encoderStep();                  // Prüfbefehl 'enc': Encoder-Zählerstand melden
}

// ===========================================================================
// Kern 1
// ===========================================================================
void setup1() {
  markStack();               // eigener 8-KB-Stapel von Kern 1
  // Antrieb auf Kern 1 (PWM-Interrupt hier); ohne 'mp spmm' bewegt er sich nicht.
  // Den ADS1256 initialisiert Kern 0 per Auftrag, sobald er bereit ist.
  drive::init(PIN_MOT_PUL, PIN_MOT_DIR, PIN_MOT_ENA, PIN_MOT_ALM, PIN_BUTTON_START, PIN_BUTTON_STOP);
}

void loop1() {
  watchdogHeartbeat();            // Lebenszeichen für Kern 0
  drive::step();              // Rampen, Ablauf, Taster, Alarm (kehrt sofort zurück)
  adcCore1Step();               // offenen ADC-Auftrag von Kern 0 erledigen
  encoderCore1Step();             // Prüfbefehl 'enc': Encoder-Pins abfragen (nur wenn aktiv)
}
