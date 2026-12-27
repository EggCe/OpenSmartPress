/*
 * SensorGuard.h - Erkennt einen Sensorfehler am Rohwert des ADS1256
 *
 * Aderbruch, fehlende Brückenspeisung oder eine gestörte SPI-Leitung zeigen sich als
 *   a) Übersteuerung: der Wert steht am positiven oder negativen Anschlag, oder
 *   b) eingefrorener Wert: SAME_MAX gleiche Rohwerte hintereinander. Bei 24 Bit und
 *      dem Eigenrauschen der Messkette kommt das im Betrieb praktisch nicht vor.
 * In beiden Fällen ist die Last unbekannt - eine Abwärtsfahrt darf nicht weiterlaufen,
 * weil die Maximalkraft sonst nie erkannt würde (z. B. Anschlag negativ bei Aderbruch).
 *
 * Läuft im ADC-Interrupt (Kern 1): nur Ganzzahlen, alles inline. Ohne Arduino-
 * Abhängigkeit, damit tests/ es auf dem PC prüfen kann.
 */
#pragma once

#include <stdint.h>

struct SensorGuard {
  enum Kind : uint8_t { OK = 0, CLIPPED = 1, FROZEN = 2 };

  // Wie ADS1256::isClipped(): ca. 0,1 % Abstand zum Vollausschlag (adc.cpp prüft die Gleichheit)
  static constexpr int32_t  CLIP_LIMIT = 0x7FFFFF - 8388;
  static constexpr uint16_t SAME_MAX  = 64;   // bei 2000 SPS 32 ms, bei 30000 SPS ca. 2 ms

  int32_t  last = 0;
  uint16_t same  = 0;      // so viele Werte gleich dem vorherigen
  uint8_t  kind     = OK;

  // Neuen Rohwert prüfen. Rückgabe: aktueller Fehlerzustand (Art), OK = Sensor plausibel.
  inline __attribute__((always_inline)) uint8_t check(int32_t raw) {
    if (raw == last) {
      if (same < SAME_MAX) same++;
    } else {
      same = 0;
      last = raw;
    }
    if (raw >= CLIP_LIMIT || raw <= -CLIP_LIMIT) kind = CLIPPED;
    else if (same >= SAME_MAX)                 kind = FROZEN;
    else                                           kind = OK;
    return kind;
  }

  void reset() { last = 0; same = 0; kind = OK; }
};
