/*
 * nullpunkt.h - Verlauf des Nullpunkts (Messwert in Ruhe) zur Beurteilung von Drift und Rauschen
 *
 * Zwischen den Pressungen ist die Wägezelle unbelastet. Jeder Rohwert, der in Ruhe anfällt (Antrieb steht,
 * kein Auftrag, SETTLE_MS nach der letzten Bewegung), geht in den laufenden Abschnitt von SECTION_MS.
 * Am Abschnittsende kommt Mittelwert, Streuung und ausgewertete Ruhezeit in einen Ring von N Einträgen
 * (240 x 2 min = 8 h). So entsteht auch im laufenden Betrieb mit Pressungen alle paar Sekunden ein
 * Nullpunktverlauf: Drift (Temperatur, Kriechen nach Last) und Rauschen in Ruhe.
 *
 * Gespeichert werden Roh-Counts ohne Tara; die Umrechnung in N macht der Leser mit der aktuellen Tara und dem
 * Faktor (eine neue Tara verschiebt dann den ganzen Verlauf gleich). Summen ganzzahlig um den ersten Wert des
 * Abschnitts (|Abweichung| <= DEV_MAX), damit es auch bei 30000 SPS billig bleibt: n <= 3,6 Mio. Werte,
 * Abweichung^2 <= 2^38 -> Quadratsumme < 2^60.
 *
 * Ohne Arduino-Abhängigkeit, damit tests/host es auf dem PC prüfen kann.
 */
#pragma once

#include <math.h>
#include <stdint.h>

struct ZeroEntry {
  uint32_t tMs;          // Ende des Abschnitts (millis)
  float    mean;       // Roh-Counts (ohne Tara)
  uint16_t sigma100;     // Streuung der Einzelwerte in 0,01 Counts (gesättigt bei 655,35)
  uint16_t quietDs;       // ausgewertete Ruhezeit in 0,1 s
};
static_assert(sizeof(ZeroEntry) == 12, "NullpunktEintrag muss 12 Byte gross sein");

class ZeroHistory {
 public:
  static constexpr uint16_t N            = 240;
  static constexpr uint32_t SECTION_MS = 120000;   // 2 min je Eintrag
  static constexpr uint32_t SETTLE_MS = 1000;     // nach einer Bewegung so lange nicht auswerten
  static constexpr uint32_t MIN_QUIET_MS   = 2000;     // weniger Ruhe im Abschnitt -> kein Eintrag
  static constexpr uint32_t GAP_MS    = 200;      // größere Lücke zwischen Ruhewerten zählt nicht als Ruhezeit
  static constexpr int32_t  DEV_MAX      = 1L << 19; // größere Abweichung vom ersten Wert: verworfen (Last aufgelegt)

  void reset() {
    head_ = 0;
    n_ = 0;
    started_ = false;
    newSection(0);
  }

  // Ein Rohwert; tMs = millis(), ruhig = Antrieb steht und kein Auftrag läuft
  void sample(int32_t counts, uint32_t tMs, bool quiet) {
    if (!started_) {
      started_ = true;
      newSection(tMs);
      disturbedMs_ = tMs;                       // auch nach dem Einschalten erst beruhigen lassen
    }
    if (tMs - start_ >= SECTION_MS) {
      closeSection(tMs);
      // bei langer Pause (keine Messwerte) neu ausrichten, sonst lückenlos weiter
      start_ = (tMs - start_ >= 2 * SECTION_MS) ? tMs : start_ + SECTION_MS;
    }
    if (!quiet) { disturbedMs_ = tMs; hasLast_ = false; return; }
    if (tMs - disturbedMs_ < SETTLE_MS) return;
    if (sectionN_ == 0) ref_ = counts;
    const int32_t d = counts - ref_;
    if (d > DEV_MAX || d < -DEV_MAX) { hasLast_ = false; return; }
    sectionN_++;
    s1_ += d;
    s2_ += (int64_t)d * d;
    if (hasLast_ && tMs - lastMs_ <= GAP_MS) quietMs_ += tMs - lastMs_;
    lastMs_ = tMs;
    hasLast_ = true;
  }

  uint16_t count() const { return n_; }
  // i = 0: ältester Eintrag
  const ZeroEntry &entry(uint16_t i) const { return ring_[(uint16_t)((head_ + N - n_ + i) % N)]; }

 private:
  void newSection(uint32_t tMs) {
    start_ = tMs;
    sectionN_ = 0;
    s1_ = 0;
    s2_ = 0;
    quietMs_ = 0;
    hasLast_ = false;
  }

  void closeSection(uint32_t tMs) {
    if (sectionN_ >= 2 && quietMs_ >= MIN_QUIET_MS) {
      const double n = (double)sectionN_;
      const double m = (double)s1_ / n;
      double var = ((double)s2_ - (double)s1_ * m) / (n - 1.0);
      if (var < 0.0) var = 0.0;
      const double sig = sqrt(var) * 100.0;
      ZeroEntry &e = ring_[head_];
      e.tMs      = tMs;
      e.mean   = (float)((double)ref_ + m);
      e.sigma100 = (uint16_t)(sig > 65535.0 ? 65535.0 : sig + 0.5);
      const uint32_t ds = (quietMs_ + 50) / 100;
      e.quietDs   = (uint16_t)(ds > 65535u ? 65535u : ds);
      head_ = (uint16_t)((head_ + 1) % N);
      if (n_ < N) n_++;
    }
    const uint32_t s = start_;
    newSection(tMs);
    start_ = s;                              // sample() setzt den neuen Anfang
  }

  ZeroEntry ring_[N];
  uint16_t head_ = 0, n_ = 0;
  bool     started_ = false;
  uint32_t start_ = 0;          // Anfang des laufenden Abschnitts
  uint32_t disturbedMs_ = 0;       // letzte Bewegung
  uint32_t lastMs_ = 0;      // letzter ausgewerteter Ruhewert
  bool     hasLast_ = false;
  int32_t  ref_ = 0;
  uint32_t sectionN_ = 0;
  int64_t  s1_ = 0, s2_ = 0;
  uint32_t quietMs_ = 0;
};
