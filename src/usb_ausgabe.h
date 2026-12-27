/*
 * usb_ausgabe.h - Messwertausgabe über USB
 *
 *   Modus 1 lesbar, 3 Plotter: Gewicht aus dem Filter (gedrosselt)
 *   Modus 2 CSV:   "seq,t_us,roh" je Messwert
 *   Modus 4 Binär: 8-Byte-Rahmen  A5 5A | seq u16 LE | counts i24 LE | CRC-8 über Byte 2..6
 *
 * Format von CSV, Binärrahmen und #CFG nur zusammen mit dem README (Datenformate) ändern.
 */
#pragma once

#include <Arduino.h>
#include "treiber/ADS1256.h"

enum OutputMode : uint8_t {
  MODE_OFF = 0, MODE_READABLE = 1, MODE_CSV = 2, MODE_PLOTTER = 3, MODE_BINARY = 4
};

void outputSample(const ADS1256::Sample &m);   // je Messwert, je nach cfg.modus
void setMode(uint8_t m);
void sendCfg();                            // "#CFG ..." mit allen Umrechnungsgrößen
void flushOutput();                        // gepufferte CSV-/Binärdaten jetzt senden
