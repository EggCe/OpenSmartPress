/*
 * filter.h - Glättung: gleitender Mittelwert über cfg.filterMs, unabhängig von der Datenrate
 *
 * Je filterBlockLength() Rohwerte werden zu einer Blocksumme zusammengefasst;
 * gemittelt wird über die letzten filterBlocks() Blöcke (max. 256). Bei kurzen
 * Zeiten ist ein Block = ein Messwert, dann ist es ein exakter gleitender Mittelwert.
 */
#pragma once

#include <Arduino.h>

// Muss nach jeder Änderung von Datenrate oder cfg.filterMs aufgerufen werden.
void     filterReset();
void     filterUpdate(int32_t x);
double   filterMean();           // geglätteter Wert in Counts
double   filterSeconds();         // tatsächliche Fensterlänge nach Rundung
uint16_t filterBlocks();          // Anzahl Blöcke im Fenster
uint32_t filterBlockLength();      // Rohwerte pro Block

double   toGrams(double counts);   // (counts - Tara) / Faktor
