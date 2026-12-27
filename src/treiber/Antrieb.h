/*
 * Antrieb.h - Ansteuerung des Closed-Loop-Schrittmotortreibers HB808C (PUL/DIR/ENA)
 *             mit kraftüberwachter Endpunkt-Kalibrierung und Pressvorgang
 *
 * Läuft komplett auf Kern 1 (gleicher Kern wie der ADS1256-Interrupt):
 *   - Schritterzeugung in Hardware mit einem PWM-Kanal des RP2350. Jeder Schritt
 *     löst einen kurzen Interrupt aus, der die Position zählt und genau am Ziel stoppt.
 *   - sampleIsr() wird aus dem ADS1256-Interrupt für JEDEN Messwert aufgerufen und
 *     stoppt eine Abwärtsfahrt sofort bei Kontakt bzw. bei Maximalkraft.
 *   - step() wird aus loop1() aufgerufen: Rampen, Ablauf von Kalibrierung und
 *     Pressvorgang, Taster, Alarmeingang, Überwachung der Messwerte.
 *
 * Pressvorgang (CommandType::PRESSEN): Eilgang bis pressApproach, mit vPressMmS bis
 * pressEnd (kalibrierter Endpunkt; Maximalkraft beendet früher), Haltezeit, zurück
 * zur Startposition. Mit Nachgiebigkeitsausgleich (compQ20 > 0) liegt das Ende um die
 * Rahmenfederung bei der aktuellen Kraft tiefer; ein Anschlag der Matrize davor beendet früher (DieStopGuard). Während Drücken und Halten schreibt sampleIsr() jede Probe
 * (Position + Last) in einen Ringpuffer, den Kern 0 mit getRecorded() leert.
 *
 * Simulation (Param::simulation): ohne Motor laufen die Schrittimpulse ins Leere, die
 * Position zählt trotzdem. sampleIsr() ersetzt die gemessene Last durch ein Modell:
 * virtuelles Werkzeug (steif) und je Pressung ein virtuelles Werkstück mit zufälliger
 * Spitzenkraft. Der ADC liefert weiter den Takt der Proben.
 *
 * Sensorfehler (SensorGuard: Rohwert übersteuert oder eingefroren) stoppt jede Abwärtsfahrt
 * sofort (Stopp::SENSOR) und verhindert ihren Start; Aufwärtsfahrten (Entlasten) bleiben möglich.
 *
 * Interrupt-Routinen und alles, was sie aufrufen, liegen im RAM (__not_in_flash_func): der
 * Flash-Cache ist mit Kern 0 (WLAN) geteilt, Cache-Fehlgriffe würden die Reaktionszeit streuen.
 *
 * Kern 0 benutzt nur: send(), stop(), status(), getEvent(), getRecorded().
 *
 * Positionsangaben in Schritten, positiv = nach unten. Nach einer Kalibrierung ist
 * Position 0 der Werkzeug-Endpunkt (erster Kontakt).
 */
#pragma once

#include <Arduino.h>
#include "AnschlagWaechter.h"

namespace drive {

// Parameter, die Kern 0 mit jedem Befehl mitschickt (Kraftwerte schon in Counts)
struct Param {
  float    stepsPerMm = 0.0f;   // 0 = nicht eingerichtet -> keine Bewegung
  uint8_t  dirDown         = 1;      // DIR-Pegel (logisch) für "nach unten"
  uint8_t  inverted    = 0;      // 1: PUL/DIR/ENA invertiert (gemeinsame Anode + Transistor)
  uint8_t  enaMode      = 0;      // 0: ENA nicht angeschlossen, 1: ENA-Ausgang benutzen
  uint8_t  almMode      = 0;      // 0: Alarmeingang aus, 1: Alarm bei LOW, 2: Alarm bei HIGH
  float    vSearchMmS      = 1.0f;   // Kontaktsuche und Überlauf
  float    vJogMmS     = 5.0f;   // Tippbetrieb und Rückfahrt
  float    accMmS2       = 20.0f;  // Beschleunigung
  float    strokeMm         = 45.0f;  // maximaler Suchweg
  int32_t  overSteps = 10;     // Überlauf nach dem Kontakt
  int32_t  calReturnSteps = 0;   // Rückstellweg nach dem Kalibrieren über dem Kontakt (0 = Startposition)
  // Kraft (von Kern 0 aus Tara und Faktor berechnet)
  int32_t  tare          = 0;      // Counts ohne Last
  int32_t  sign    = 1;      // +1/-1, damit Last positiv ist (Vorzeichen des Faktors)
  int32_t  contactCounts = 1000;   // Kontakt: Laständerung gegenüber dem Start
  int32_t  maxCounts     = 500000; // Maximalkraft über Tara: Abwärtsfahrt stoppt sofort
  // Pressvorgang (absolute Positionen, 0 = Werkzeug-Endpunkt)
  int32_t  pressApproach = 0;      // Ende des Eilgangs, ab hier mit vPressMmS
  int32_t  pressEnd    = 0;      // Ende des Pressens (kalibrierter tatsächlicher Endpunkt)
  float    vPressMmS     = 1.0f;   // Pressgeschwindigkeit
  float    vApproachMmS   = 3.0f;   // Anfahrt bis pressApproach
  float    vReturnMmS     = 3.0f;   // Rückfahrt nach dem Pressen
  uint32_t holdMs        = 0;      // Haltezeit am Ende
  // Nachgiebigkeitsausgleich beim Drücken: der Rahmen federt unter der Setzkraft zurück, die
  // Motorposition allein trifft den Endpunkt der Matrize deshalb nicht. Ziel ist die Stelle, an der
  // pos - (last - compRef) * Nachgiebigkeit = pressEnd ist (gleiche wahre Lage wie beim
  // Kalibrieren). Ein steiler Kraftanstieg davor (Anschlag der Matrize) beendet das Drücken auch.
  int32_t  compQ20  = 0;      // Nachgiebigkeit in Schritten je Count x 2^20 (0 = aus)
  int32_t  compRef  = 0;      // Last am kalibrierten Endpunkt (Counts über Tara)
  int32_t  pressEndMax = 0;      // weiteste Fahrt beim Drücken (pressEnd + größter Ausgleich)
  DieStopGuard::Limit blockShort;   // Anschlagerkennung: kurzes Fenster dicht am Ziel ...
  DieStopGuard::Limit blockLong;   // ... und langes Fenster schon weiter davor
  // Simulation ohne Motor und Last: die Kraft wird im ADC-Interrupt aus der Position berechnet
  uint8_t  simulation     = 0;
  float    countsPerGram = 16.1f; // |Faktor|, rechnet die simulierte Kraft in Counts um
  float    simToolMm  = 15.0f; // virtuelles Werkzeug so weit unter der Position beim Einschalten
  float    simHeightMm     = 3.0f;  // virtuelles Werkstück steht so weit über dem Werkzeug
  float    simFminG       = 25000.0f;   // Spitzenkraft je Pressung zufällig zwischen min und max
  float    simFmaxG       = 35000.0f;
  float    simNoiseG   = 30.0f;      // Rauschen ca. +- so viel Gramm
  float    simCrackFraction  = 1.0f / 12.0f;   // Anteil der Pressungen mit Riss (0..1)
  float    simPeak      = 0.12f;      // Einführspitze als Anteil der Spitzenkraft (0 = keine)
};

enum class State : uint8_t {
  READY = 0, MOVING, SEARCH, OVERTRAVEL, RETURN,
  PR_APPROACH, PR_PRESSING, PR_HOLDING, PR_RETURN
};

enum class StopReason : uint8_t {
  NONE = 0, TARGET, CONTACT, FORCE, ALARM, BUTTON, COMMAND, NO_SAMPLES, NO_CONTACT,
  SENSOR,           // Rohwert übersteuert oder eingefroren (SensorGuard): Last unbekannt
  DIE_STOP          // Drücken: Anschlag der Matrize erkannt (Kraft steigt so steil wie am Rahmen)
};

enum class CommandType : uint8_t { NONE = 0, MOVE, CALIBRATE, ZERO, ENA_ON, ENA_OFF, PARAM, PRESS };

enum class EventType : uint8_t {
  NONE = 0, MOVE_DONE, CAL_DONE, CAL_ERROR, START_BUTTON, ALARM, PRESS_DONE, PRESS_ERROR,
  SENSOR            // Sensorfehler beginnt (a = SensorGuard::Art) bzw. endet (a = 0)
};

struct Event {
  EventType type   = EventType::NONE;
  StopReason       reason = StopReason::NONE;
  int32_t     a = 0, b = 0, c = 0;
  // CAL_DONE:    a = Kontakttiefe ab Start, b = Überlauf, c = Kraft (Counts über Tara)
  // PRESS_DONE: grund = ZIEL, KRAFT oder ANSCHLAG (Ende des Pressens), a = Position am Ende des Pressens
  // PRESS_ERROR: grund = Abbruchursache, a = Position, b = 1: zur Startposition zurückgefahren
  // SENSOR:        a = SensorGuard::Art (0 = wieder in Ordnung), b = letzter Rohwert
};

// Eine Probe des Pressvorgangs (aus dem ADC-Interrupt). 12 statt 16 Byte: die Phase
// steckt in den oberen 2 Bit der Position (+-536 Mio. Schritte reichen für jeden Hub).
enum : uint8_t { PHASE_PRESSING = 2, PHASE_HOLDING = 3 };
struct PressSample {
  uint32_t tMicros;
  int32_t  position : 30; // Schritte
  uint32_t phase    : 2;  // PHASE_PRESSING / PHASE_HOLDING
  int32_t  load;          // Counts über Tara, Last positiv
};
static_assert(sizeof(PressSample) == 12, "Probe muss 12 Byte gross sein");

struct Status {
  State state;
  bool    running;
  bool    referenced;   // Position bezieht sich auf den Werkzeug-Endpunkt
  bool    alarm;
  bool    enaOn;
  int32_t position;       // Schritte, + = unten
  int32_t loadCounts;     // aktuelle Last über Tara (Counts, Mittel über 4 Werte)
  StopReason   lastStop;
  uint8_t sensor;         // SensorGuard::Art (0 = in Ordnung; in der Simulation immer 0)
};

// ----- Kern 1 -----
void init(uint8_t pinPulse, uint8_t pinDir, uint8_t pinEna, uint8_t pinAlm,
          uint8_t pinStart, uint8_t pinStop);
void step();                                    // aus loop1()
void sampleIsr(uint32_t tMicros, int32_t counts); // aus dem ADS1256-Interrupt

// ----- Kern 0 -----
bool    send(CommandType type, int32_t steps, const Param &p);   // false = Kern 1 noch beschäftigt
void    stop();                                   // sofort anhalten (Vorrang vor allem)
void    emergencyStop();                                 // Impulse per Hardware sperren, auch wenn Kern 1 hängt (vor Neustart)
Status  status();
bool    getEvent(Event &e);
bool    busy();                            // fährt, Kalibrierung oder Pressvorgang läuft
bool    getRecorded(PressSample &p);               // nächste Probe des Pressvorgangs
uint32_t recordingLost();                   // Proben verworfen, weil der Ringpuffer voll war
const char *stateText(State z);
const char *stopText(StopReason s);

}  // namespace antrieb
