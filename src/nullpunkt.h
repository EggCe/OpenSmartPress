/*
 * nullpunkt.h - Verlauf des Nullpunkts (Messwert in Ruhe) zur Beurteilung von Drift und Rauschen
 *
 * Zwischen den Pressungen ist die Wägezelle unbelastet. Jeder Rohwert, der in Ruhe anfällt (Antrieb steht,
 * kein Auftrag, BERUHIGEN_MS nach der letzten Bewegung), geht in den laufenden Abschnitt von ABSCHNITT_MS.
 * Am Abschnittsende kommt Mittelwert, Streuung und ausgewertete Ruhezeit in einen Ring von N Einträgen
 * (240 x 2 min = 8 h). So entsteht auch im laufenden Betrieb mit Pressungen alle paar Sekunden ein
 * Nullpunktverlauf: Drift (Temperatur, Kriechen nach Last) und Rauschen in Ruhe.
 *
 * Gespeichert werden Roh-Counts ohne Tara; die Umrechnung in N macht der Leser mit der aktuellen Tara und dem
 * Faktor (eine neue Tara verschiebt dann den ganzen Verlauf gleich). Summen ganzzahlig um den ersten Wert des
 * Abschnitts (|Abweichung| <= ABW_MAX), damit es auch bei 30000 SPS billig bleibt: n <= 3,6 Mio. Werte,
 * Abweichung^2 <= 2^38 -> Quadratsumme < 2^60.
 *
 * Ohne Arduino-Abhängigkeit, damit tests/host es auf dem PC prüfen kann.
 */
#pragma once

#include <math.h>
#include <stdint.h>

struct NullpunktEintrag {
  uint32_t tMs;          // Ende des Abschnitts (millis)
  float    mittel;       // Roh-Counts (ohne Tara)
  uint16_t sigma100;     // Streuung der Einzelwerte in 0,01 Counts (gesättigt bei 655,35)
  uint16_t ruheDs;       // ausgewertete Ruhezeit in 0,1 s
};
static_assert(sizeof(NullpunktEintrag) == 12, "NullpunktEintrag muss 12 Byte gross sein");

class NullpunktVerlauf {
 public:
  static constexpr uint16_t N            = 240;
  static constexpr uint32_t ABSCHNITT_MS = 120000;   // 2 min je Eintrag
  static constexpr uint32_t BERUHIGEN_MS = 1000;     // nach einer Bewegung so lange nicht auswerten
  static constexpr uint32_t MINDEST_MS   = 2000;     // weniger Ruhe im Abschnitt -> kein Eintrag
  static constexpr uint32_t LUECKE_MS    = 200;      // größere Lücke zwischen Ruhewerten zählt nicht als Ruhezeit
  static constexpr int32_t  ABW_MAX      = 1L << 19; // größere Abweichung vom ersten Wert: verworfen (Last aufgelegt)

  void reset() {
    kopf_ = 0;
    n_ = 0;
    gestartet_ = false;
    abschnittNeu(0);
  }

  // Ein Rohwert; tMs = millis(), ruhig = Antrieb steht und kein Auftrag läuft
  void probe(int32_t counts, uint32_t tMs, bool ruhig) {
    if (!gestartet_) {
      gestartet_ = true;
      abschnittNeu(tMs);
      unruheMs_ = tMs;                       // auch nach dem Einschalten erst beruhigen lassen
    }
    if (tMs - start_ >= ABSCHNITT_MS) {
      abschnittSchliessen(tMs);
      // bei langer Pause (keine Messwerte) neu ausrichten, sonst lückenlos weiter
      start_ = (tMs - start_ >= 2 * ABSCHNITT_MS) ? tMs : start_ + ABSCHNITT_MS;
    }
    if (!ruhig) { unruheMs_ = tMs; hatLetzten_ = false; return; }
    if (tMs - unruheMs_ < BERUHIGEN_MS) return;
    if (zn_ == 0) bezug_ = counts;
    const int32_t d = counts - bezug_;
    if (d > ABW_MAX || d < -ABW_MAX) { hatLetzten_ = false; return; }
    zn_++;
    s1_ += d;
    s2_ += (int64_t)d * d;
    if (hatLetzten_ && tMs - letzterMs_ <= LUECKE_MS) ruheMs_ += tMs - letzterMs_;
    letzterMs_ = tMs;
    hatLetzten_ = true;
  }

  uint16_t anzahl() const { return n_; }
  // i = 0: ältester Eintrag
  const NullpunktEintrag &eintrag(uint16_t i) const { return ring_[(uint16_t)((kopf_ + N - n_ + i) % N)]; }

 private:
  void abschnittNeu(uint32_t tMs) {
    start_ = tMs;
    zn_ = 0;
    s1_ = 0;
    s2_ = 0;
    ruheMs_ = 0;
    hatLetzten_ = false;
  }

  void abschnittSchliessen(uint32_t tMs) {
    if (zn_ >= 2 && ruheMs_ >= MINDEST_MS) {
      const double n = (double)zn_;
      const double m = (double)s1_ / n;
      double var = ((double)s2_ - (double)s1_ * m) / (n - 1.0);
      if (var < 0.0) var = 0.0;
      const double sig = sqrt(var) * 100.0;
      NullpunktEintrag &e = ring_[kopf_];
      e.tMs      = tMs;
      e.mittel   = (float)((double)bezug_ + m);
      e.sigma100 = (uint16_t)(sig > 65535.0 ? 65535.0 : sig + 0.5);
      const uint32_t ds = (ruheMs_ + 50) / 100;
      e.ruheDs   = (uint16_t)(ds > 65535u ? 65535u : ds);
      kopf_ = (uint16_t)((kopf_ + 1) % N);
      if (n_ < N) n_++;
    }
    const uint32_t s = start_;
    abschnittNeu(tMs);
    start_ = s;                              // probe() setzt den neuen Anfang
  }

  NullpunktEintrag ring_[N];
  uint16_t kopf_ = 0, n_ = 0;
  bool     gestartet_ = false;
  uint32_t start_ = 0;          // Anfang des laufenden Abschnitts
  uint32_t unruheMs_ = 0;       // letzte Bewegung
  uint32_t letzterMs_ = 0;      // letzter ausgewerteter Ruhewert
  bool     hatLetzten_ = false;
  int32_t  bezug_ = 0;
  uint32_t zn_ = 0;
  int64_t  s1_ = 0, s2_ = 0;
  uint32_t ruheMs_ = 0;
};
