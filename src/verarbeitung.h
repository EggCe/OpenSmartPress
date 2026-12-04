/*
 * verarbeitung.h - Messwerte auf Kern 0 abholen und verarbeiten
 *
 * Für jeden Messwert: Glättung, Überwachung (Überlast, ADC-Übersteuerung),
 * Web-Diagramm und -Statistik, Nullpunktverlauf, laufender Auftrag, USB-Ausgabe. Dazu die
 * Erkennung eines DRDY-Timeouts.
 */
#pragma once

#include <Arduino.h>
#include "nullpunkt.h"

// Aus loop(): angefallene Messwerte verarbeiten (max. 1024 je Aufruf), sonst Timeout prüfen.
void messwerteAbholen();

// Nach Pausen ohne Messwerte (ADC-Auftrag, Flash schreiben, Ratenwechsel) aufrufen,
// damit kein falscher DRDY-Timeout gemeldet wird. meldungZuruecksetzen: Timeout-Zustand löschen.
void messTimeoutNeustart(bool meldungZuruecksetzen = false);

// Nullpunkt in Ruhe (Antrieb steht, kein Auftrag), je 2 min ein Eintrag (nullpunkt.h), für die MCP-Diagnose
const NullpunktVerlauf &nullpunktVerlauf();
