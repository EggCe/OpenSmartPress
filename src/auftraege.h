/*
 * auftraege.h - Nicht blockierende Aufträge über n Messwerte (Kern 0):
 *               Tara, Kalibrierung, Rauschanalyse und Rauschvergleich mehrerer Datenraten
 */
#pragma once

#include <Arduino.h>
#include "statistik.h"

enum Job : uint8_t {
  JOB_NONE = 0, JOB_TARE, JOB_CALIBRATE, JOB_NOISE, JOB_COMPARE
};

constexpr uint8_t COMPARE_MAX = 16;
extern const float COMPARE_DEFAULT[8];

bool jobRunning();                                  // Auftrag oder Rauschvergleich aktiv
void startJob(Job a, uint32_t n, uint32_t discard = 0);
void startCalibration(float weightG, uint32_t n);
void abortJob(const char *reason);
void jobClipped();                            // ADC war während der Aufnahme übersteuert
// Messwert an einen laufenden Auftrag geben. Rückgabe true, wenn ein Auftrag lief.
bool jobSample(const ADS1256::Sample &m);

void startCompare(float seconds, const float *rates, uint8_t count);
bool compareDue();                               // nächster Ratenwechsel steht an
void compareStep();                               // aus loop(), nicht während der Verarbeitung

// Letzte Rauschanalyse ('n') und letzter vollständiger Rauschvergleich ('nv') für die MCP-Diagnose
bool    lastNoiseAnalysis(NoiseResult &e, uint32_t &timeMs);          // false: keine seit dem Einschalten
uint8_t lastNoiseCompare(const NoiseResult *&e, uint32_t &timeMs); // Anzahl Raten, 0 = keiner
