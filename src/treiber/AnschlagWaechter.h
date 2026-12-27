/*
 * DieStopGuard.h - Erkennt beim Drücken mit Nachgiebigkeitsausgleich den Anschlag der Matrize
 *
 * Steht der Presskopf auf der Matrize, federt nur noch der Rahmen: die Kraft steigt so steil wie die
 * Rahmensteifigkeit (1 / Nachgiebigkeit). Das ausgeglichene Ziel weicht dann genauso schnell nach unten aus,
 * wie der Motor fährt - der Restweg wird nicht mehr kleiner. Ohne Anschlagerkennung endet die Fahrt erst bei
 * der Maximalkraft. Deshalb zwei Prüfungen (Kraftanstieg über ein Wegfenster):
 *   kurz: 0,02 mm, halbe Rahmensteifigkeit, nur bis 0,1 mm vor dem Ziel (schnell)
 *   lang: 0,08 mm, 70 % der Rahmensteifigkeit, schon bis 0,5 mm vor dem Ziel. Das lange Fenster unterscheidet
 *         den Anschlag sicher vom Ruckeln beim Setzen (an 45 aufgezeichneten Patronen geprüft, tests/host).
 *
 * check() läuft im ADC-Interrupt (Kern 1): nur Ganzzahlen, alles inline. Ohne Arduino-Abhängigkeit,
 * damit tests/host es auf dem PC prüfen kann.
 */
#pragma once

#include <math.h>
#include <stdint.h>

struct DieStopGuard {
  static constexpr int32_t N = 256;     // Ringgröße in Schritten (Zweierpotenz, > jedes Fenster)

  struct Limit {
    int32_t window = 0;                // Kraftanstieg über so viele Schritte ...
    int32_t counts  = 0;                // ... von mindestens so vielen Counts (0 = Prüfung aus)
    int32_t range = 0;                // erst so viele Schritte vor dem ausgeglichenen Ziel
  };

  // Grenzen aus Nachgiebigkeit (Schritte je Count) und Schritten/mm (Kern 0)
  static Limit limit(double stepsPerCount, double stepsPerMm, double windowMm, double fraction,
                       double rangeMm, int32_t windowMax) {
    Limit g;
    int32_t w = (int32_t)lround(windowMm * stepsPerMm);
    if (w < 2) w = 2;
    if (w > windowMax) w = windowMax;
    g.window = w;
    g.counts  = (int32_t)lround(fraction * (double)w / stepsPerCount);
    g.range = (int32_t)lround(rangeMm * stepsPerMm);
    return g;
  }
  static Limit limitShort(double stepsPerCount, double stepsPerMm) {
    return limit(stepsPerCount, stepsPerMm, 0.02, 0.5, 0.1, 32);
  }
  static Limit limitLong(double stepsPerCount, double stepsPerMm) {
    return limit(stepsPerCount, stepsPerMm, 0.08, 0.7, 0.5, N - 8);
  }

  int32_t load[N];                      // Last beim Erreichen der Position
  int32_t pos    = 0;                   // letzte eingetragene Position
  int32_t count = 0;                   // eingetragene Positionen seit start()

  void start(int32_t position) { pos = position; count = 0; }

  // Neuer Messwert: Position p, Last m, Restweg bis zum ausgeglichenen Ziel. true = Anschlag erkannt
  inline __attribute__((always_inline)) bool check(int32_t p, int32_t m, int32_t remaining, const Limit &shortLimit,
                                                    const Limit &longLimit) {
    if (p > pos) {                      // neue Position(en): Last eintragen
      int32_t q = pos;
      if (p - q > N) q = p - N;
      while (q < p) { q++; load[q & (N - 1)] = m; }
      count += p - pos;
      pos = p;
    }
    return steep(p, m, remaining, shortLimit) || steep(p, m, remaining, longLimit);
  }

 private:
  inline __attribute__((always_inline)) bool steep(int32_t p, int32_t m, int32_t remaining, const Limit &g) const {
    return g.counts > 0 && remaining <= g.range && count > g.window &&
           m - load[(p - g.window) & (N - 1)] >= g.counts;
  }
};
