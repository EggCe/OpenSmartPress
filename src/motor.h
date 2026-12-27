/*
 * motor.h - Antrieb auf Kern 0: Parameter, Sicherheitsprüfungen, Meldungen, Befehle
 *
 * Die Bewegung selbst und die Kraftüberwachung laufen auf Kern 1 (treiber/Antrieb.cpp).
 * Kraftgrenzen werden hier aus aktueller Tara und Faktor in Counts umgerechnet und
 * mit jedem Befehl an Kern 1 geschickt.
 */
#pragma once

#include <Arduino.h>
#include "treiber/Antrieb.h"

bool driveSend(drive::CommandType t, int32_t steps);   // mit aktuellen Parametern
void driveEvents();                                     // aus loop(): Meldungen von Kern 1
void motorCommand(const char *a1, const char *a2);             // Befehl 'mot'
void motorParameter(const char *name, const char *value);      // Befehl 'mp'
double motorMaxForceG();                                      // wirksame Maximalkraft (<= Nennlast)
bool motorEndpointCurrent();                                  // Hub seit dem Einschalten kalibriert
float motorCompliance();                                  // Nachgiebigkeitsausgleich in µm/N (0 = aus)
int32_t motorPressEndMax();                                 // weiteste Fahrt beim Setzen (Schritte, mit Ausgleich)
bool motorSimulation();                                       // Simulation ohne Motor aktiv
void motorSetSimulation(bool an);                          // Befehl 'sim an|aus'
void motorSimParameter(const char *name, const char *value);    // Befehl 'sim <name> <wert>' bzw. 'sim par'

// Parameter des Kraftmodells (nur im RAM; die Pressseite merkt sie sich im Browser)
struct SimSettings {
  float toolMm;         // virtuelles Werkzeug so weit unter der Position beim Einschalten
  float pathMm;              // Höhe des Werkstücks über dem Werkzeug = Fügeweg
  float fminG, fmaxG;       // Spitzenkraft je Pressung zufällig dazwischen
  float noiseG;          // Rauschen +- g
  float crackPercent;        // Anteil der Pressungen mit Riss
  float peakPercent;      // Einführspitze in % der Spitzenkraft
};
const SimSettings &motorSimSettings();
