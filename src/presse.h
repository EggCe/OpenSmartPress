/*
 * presse.h - Pressvorgang auf Kern 0: Startprüfung, Aufzeichnung Kraft über Weg,
 *            Kennwerte, Speichern in der aktiven Sitzung
 *
 * Die Bewegung läuft auf Kern 1 (antrieb, CommandType::PRESSEN). Kern 0 leert in
 * pressStep() den Probenpuffer, fasst die Proben zu höchstens PRESS_POINTS_MAX
 * Wegabschnitten zusammen und berechnet die Kennwerte exakt aus allen Proben.
 * Nach der Rückfahrt (Antrieb steht) wird die Pressung im Flash gespeichert.
 *
 * Zusätzlich landet jede Probe kompakt (8 Byte) in einem Ringpuffer, den der Browser
 * während der Pressung über GET /presse/roh abholt. Der Browser baut daraus die Kurve
 * mit einem Punkt je Motorschritt und speichert die Rohdaten selbst (IndexedDB); der
 * Pico rechnet dafür nichts zusätzlich.
 */
#pragma once

#include <Arduino.h>
#include "sitzungen.h"
#include "treiber/Antrieb.h"

constexpr float N_PER_GRAM = 0.00980665f;

bool pressStart(const char *source);          // false: Voraussetzung fehlt (Meldung ausgegeben)
bool pressReady(char *reason, size_t n);        // Voraussetzungen erfüllt? sonst kurzer Grund
void pressStep();                            // aus loop()
void pressEvent(const drive::Event &e); // PRESS_DONE / PRESS_ERROR
bool pressRunning();

// Live-Daten der laufenden bzw. letzten Pressung (für /presse/status)
uint16_t          pressLiveCount();
const PressPoint *pressLivePoints();
float             pressLiveStartMm();
float             pressLivePointMm();
uint32_t          pressLiveId();                // ändert sich mit jeder neuen Pressung

// ----- Rohdaten für den Browser (GET /presse/roh) -----
// Eine Probe, little-endian: t4 = Zeit in 4 µs (läuft alle 262 ms über), last = Counts über
// Tara (int24), pos = Bit 0..22 Schritte ab startStep (vorzeichenbehaftet), Bit 23 = Haltezeit.
struct RawSample {
  uint16_t t4;
  uint8_t  load[3];
  uint8_t  pos[3];
};
static_assert(sizeof(RawSample) == 8, "RohProbe muss 8 Byte gross sein");
constexpr uint32_t RAW_N = 16384;                // Zweierpotenz: ca. 8 s bei 2000 SPS (128 KB RAM)

struct RawInfo {
  uint32_t id;              // zählt je gestarteter Pressung hoch
  uint32_t count;          // Proben dieser Pressung bisher (= PressHeader::proben am Ende)
  uint32_t t0;              // µs-Zeitstempel der ersten Probe
  int32_t  startStep;    // Bezug für pos
  float    spmm, absFactor, sps;   // Schritte/mm, |Faktor| (Counts/g), Datenrate
  uint32_t nr;              // gespeicherte Pressnummer, 0 = (noch) nicht gespeichert
  uint16_t batchId;             // Sitzung, in der gespeichert wurde
  bool     run;
};
RawInfo         pressRawInfo();
const RawSample *pressRawBuffer();               // RAW_N Einträge, Index & (RAW_N - 1)
