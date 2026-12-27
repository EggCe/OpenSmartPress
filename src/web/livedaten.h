/*
 * livedaten.h - Daten für die Weboberfläche (Kern 0, für jeden Messwert)
 *
 * Diagrammpunkte (Mittel/Min/Max/geglättet, 50 pro Sekunde) in einem Ringpuffer
 * und die Live-Statistik über webStatSec Sekunden bei voller Datenrate.
 */
#pragma once

#include <Arduino.h>
#include "../statistik.h"

// Ein Punkt für das Web-Diagramm (Zusammenfassung von graphLength Rohwerten)
struct GraphPoint {
  uint32_t tMs;         // Zeitstempel des letzten Werts (ms seit Start)
  float    mean;      // Counts
  int32_t  minimum;
  int32_t  maximum;
  float    smoothed;  // Counts, Ausgang des Glättungsfilters
};

constexpr uint32_t POINTS_SIZE = 1024;      // Zweierpotenz, ca. 20 s Vorrat

// Lesezugriff für /daten
extern GraphPoint          points[POINTS_SIZE];
extern uint32_t       pointCounter;            // insgesamt erzeugte Punkte
extern uint32_t       graphLength;             // Rohwerte pro Punkt
extern NoiseResult webResult;                  // letzte abgeschlossene Live-Statistik
extern uint32_t       webResultId;                // 0 = noch kein Ergebnis
extern double         webResultSmooth;             // sigma geglättet in Counts (0 = zu wenige Werte)
extern float          webStatSec;              // Dauer der Live-Statistik

void graphReset();                             // nach Ratenwechsel
void webStatReset();                           // nach Ratenwechsel oder neuer Dauer
void liveTimeRestart();                       // Zeitachse neu beginnen (nach 'init')
void webClipped();                        // ADC übersteuert: im laufenden Fenster vermerken
void webRecord(const ADS1256::Sample &m);
