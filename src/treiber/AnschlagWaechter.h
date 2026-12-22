/*
 * AnschlagWaechter.h - Erkennt beim Drücken mit Nachgiebigkeitsausgleich den Anschlag der Matrize
 *
 * Steht der Presskopf auf der Matrize, federt nur noch der Rahmen: die Kraft steigt so steil wie die
 * Rahmensteifigkeit (1 / Nachgiebigkeit). Das ausgeglichene Ziel weicht dann genauso schnell nach unten aus,
 * wie der Motor fährt - der Restweg wird nicht mehr kleiner. Ohne Anschlagerkennung endet die Fahrt erst bei
 * der Maximalkraft. Deshalb zwei Prüfungen (Kraftanstieg über ein Wegfenster):
 *   kurz: 0,02 mm, halbe Rahmensteifigkeit, nur bis 0,1 mm vor dem Ziel (schnell)
 *   lang: 0,08 mm, 70 % der Rahmensteifigkeit, schon bis 0,5 mm vor dem Ziel. Das lange Fenster unterscheidet
 *         den Anschlag sicher vom Ruckeln beim Setzen (an 45 aufgezeichneten Patronen geprüft, tests/host).
 *
 * pruefe() läuft im ADC-Interrupt (Kern 1): nur Ganzzahlen, alles inline. Ohne Arduino-Abhängigkeit,
 * damit tests/host es auf dem PC prüfen kann.
 */
#pragma once

#include <math.h>
#include <stdint.h>

struct AnschlagWaechter {
  static constexpr int32_t N = 256;     // Ringgröße in Schritten (Zweierpotenz, > jedes Fenster)

  struct Grenze {
    int32_t fenster = 0;                // Kraftanstieg über so viele Schritte ...
    int32_t counts  = 0;                // ... von mindestens so vielen Counts (0 = Prüfung aus)
    int32_t bereich = 0;                // erst so viele Schritte vor dem ausgeglichenen Ziel
  };

  // Grenzen aus Nachgiebigkeit (Schritte je Count) und Schritten/mm (Kern 0)
  static Grenze grenze(double schritteProCount, double schritteProMm, double fensterMm, double anteil,
                       double bereichMm, int32_t fensterMax) {
    Grenze g;
    int32_t w = (int32_t)lround(fensterMm * schritteProMm);
    if (w < 2) w = 2;
    if (w > fensterMax) w = fensterMax;
    g.fenster = w;
    g.counts  = (int32_t)lround(anteil * (double)w / schritteProCount);
    g.bereich = (int32_t)lround(bereichMm * schritteProMm);
    return g;
  }
  static Grenze grenzeKurz(double schritteProCount, double schritteProMm) {
    return grenze(schritteProCount, schritteProMm, 0.02, 0.5, 0.1, 32);
  }
  static Grenze grenzeLang(double schritteProCount, double schritteProMm) {
    return grenze(schritteProCount, schritteProMm, 0.08, 0.7, 0.5, N - 8);
  }

  int32_t last[N];                      // Last beim Erreichen der Position
  int32_t pos    = 0;                   // letzte eingetragene Position
  int32_t anzahl = 0;                   // eingetragene Positionen seit start()

  void start(int32_t position) { pos = position; anzahl = 0; }

  // Neuer Messwert: Position p, Last m, Restweg bis zum ausgeglichenen Ziel. true = Anschlag erkannt
  inline __attribute__((always_inline)) bool pruefe(int32_t p, int32_t m, int32_t rest, const Grenze &kurz,
                                                    const Grenze &lang) {
    if (p > pos) {                      // neue Position(en): Last eintragen
      int32_t q = pos;
      if (p - q > N) q = p - N;
      while (q < p) { q++; last[q & (N - 1)] = m; }
      anzahl += p - pos;
      pos = p;
    }
    return steil(p, m, rest, kurz) || steil(p, m, rest, lang);
  }

 private:
  inline __attribute__((always_inline)) bool steil(int32_t p, int32_t m, int32_t rest, const Grenze &g) const {
    return g.counts > 0 && rest <= g.bereich && anzahl > g.fenster &&
           m - last[(p - g.fenster) & (N - 1)] >= g.counts;
  }
};
