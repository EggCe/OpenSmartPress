/*
 * konfig.h - Hardware-Konstanten, Pins und Grenzwerte
 *
 * Alles, was vom Aufbau abhängt (Verdrahtung, Referenz, Wägezelle), steht hier.
 */
#pragma once

#include <Arduino.h>

// Die Firmware ist nur für den Raspberry Pi Pico 2 W mit ARM-Kernen (Cortex-M33). RISC-V geht nicht: Inline-Assembler
// (Stapelzeiger in watchdog.cpp) und __dmb() sind ARM-spezifisch.
#if !defined(ARDUINO_RASPBERRY_PI_PICO_2W)
#error "Board 'Raspberry Pi Pico 2W' waehlen."
#endif
#if !defined(__ARM_ARCH_8M_MAIN__)
#error "Unter Werkzeuge -> CPU Architecture 'ARM' waehlen (RISC-V wird nicht unterstuetzt)."
#endif

// ===========================================================================
// ADS1256 an SPI0
// ===========================================================================
constexpr uint8_t PIN_SPI_SCK  = 18;
constexpr uint8_t PIN_SPI_MOSI = 19;   // Pico TX -> ADS1256 DIN
constexpr uint8_t PIN_SPI_MISO = 16;   // Pico RX <- ADS1256 DOUT
constexpr uint8_t PIN_ADS_CS   = 17;   // manuell als GPIO
constexpr uint8_t PIN_ADS_DRDY = 20;
constexpr int8_t  PIN_ADS_PDWN = 21;   // -1, falls nicht verwendet

// ===========================================================================
// Schrittmotortreiber HB808C (Signaleingänge 4,5-28 V -> 5-V-Pegelwandler bzw. Transistoren nötig!)
// ===========================================================================
constexpr uint8_t PIN_MOT_PUL     = 2;   // Schrittimpulse (PWM)
constexpr uint8_t PIN_MOT_DIR     = 3;   // Richtung
constexpr uint8_t PIN_MOT_ENA     = 4;   // Freigabe (optional, siehe 'mp ena')
constexpr uint8_t PIN_MOT_ALM     = 5;   // Alarmausgang des Treibers (optional, siehe 'mp alm')
constexpr uint8_t PIN_BUTTON_START = 6;   // Taster gegen GND: Endpunkt-Kalibrierung starten
constexpr uint8_t PIN_BUTTON_STOP = 7;   // Taster gegen GND: sofort anhalten

// Nur für den Prüfbefehl 'enc': Encoder EA+/EB+ des Motors über Spannungsteiler 10k/20k (5 V -> 3,3 V)
constexpr uint8_t PIN_ENCODER_A     = 10;
constexpr uint8_t PIN_ENCODER_B     = 11;

// ===========================================================================
// Analoge Kenngrößen und Grenzwerte
// ===========================================================================
constexpr float    VREF_V         = 2.50f;      // ADR03
constexpr float    ADS_CLOCK_HZ    = 8000000.0f; // ADS1256-Quarz: Steuerplatine 8 MHz (Y1), ADS1256-Modul 7,68 MHz
constexpr uint32_t SPI_CLOCK_HZ    = 1900000;    // max. fCLKIN/4 (1,92 MHz bei 7,68 MHz, 2 MHz bei 8 MHz)
constexpr float    EXCITATION_V     = 5.00f;      // Brückenspeisung (LT3042)
constexpr float    RATED_LOAD_G     = 50000.0f;   // 50 kg
constexpr float    WARN_LIMIT_G   = 50000.0f;   // 100 % Nennlast
constexpr float    ALARM_LIMIT_G  = 60000.0f;   // 120 % (sichere Überlast)
constexpr float    WARN_HYSTERESIS = 0.98f;      // Rückfall erst unter 98 % der Grenze

// Pressweg: gepresst (und aufgezeichnet) wird ab höchstens so weit über dem kalibrierten Werkzeug-Endpunkt
// ('mp anfahrt', bis zum größten Hub von 45 mm), darüber Anfahrt. Die 1984 Punkte der Pico-Kurve verteilen sich
// auf diesen Weg, daher so knapp wie möglich einstellen. Standard ist PRESS_PATH_DEFAULT_MM.
constexpr float    PRESS_PATH_MAX_MM      = 45.0f;
constexpr float    PRESS_PATH_DEFAULT_MM = 5.0f;
// Pressvorgang: Geschwindigkeit der Anfahrt bis zum Anfahrpunkt und der Rückfahrt ('mp vanfahrt' / 'mp vrueck')
constexpr float    PRESS_V_DEFAULT_MMS = 3.0f;
constexpr float    PRESS_V_MIN_MMS      = 0.1f;
constexpr float    PRESS_V_MAX_MMS      = 50.0f;
// Hub kalibrieren: nach dem Endpunkt so weit über den Werkzeug-Endpunkt zurückfahren ('mp kalrueck', 0 = zurück
// zur Startposition). Höchstens der nutzbare Hub ('mp hub'), auch wenn das über der Startposition liegt.
constexpr float    CAL_RETURN_MAX_MM      = 45.0f;
// Nachgiebigkeitsausgleich beim Setzen ('mp nachg' in µm/N, 0 = aus): Obergrenze (gespeichert in 0,001 µm/N, uint16)
constexpr float    COMPLIANCE_MAX_UM_N        = 50.0f;

// Startwert für den Kalibrierfaktor, solange nicht kalibriert wurde:
// 1,5 mV/V * 5 V = 7,5 mV bei 50 kg; 1 Count = 9,313 nV  ->  ca. 16,1 Counts/g
constexpr float DEFAULT_FACTOR = 16.1f;
