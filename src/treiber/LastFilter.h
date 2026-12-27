/*
 * LoadFilter.h - Kurzes (4 Werte) und langsames (ca. 32 Werte) Mittel der Last für die Kraftüberwachung
 *
 * Gefiltert wird die Last über Tara. Ändert sich Tara oder Vorzeichen, müssen die Filterwerte auf den neuen
 * Bezug umgerechnet werden (changeReference): sonst vergleicht die Kontaktsuche direkt nach einer neuen Tara Werte
 * mit altem und neuem Nullpunkt - Kontakt in der Luft oder um die Taraänderung zu spät.
 *
 * newVal() läuft im ADC-Interrupt (Kern 1): nur Ganzzahlen, inline. Ohne Arduino-Abhängigkeit (tests/host).
 */
#pragma once

#include <stdint.h>

struct LoadFilter {
  int32_t          buf[4] = {0, 0, 0, 0};
  uint8_t          index  = 0;
  int32_t          sum  = 0;
  volatile int32_t emaQ4  = 0;          // langsames Mittel (x16), ca. 16 ms bei 2000 SPS

  // Neue Last; Rückgabe: Mittel über 4 Werte
  inline __attribute__((always_inline)) int32_t newVal(int32_t load) {
    sum += load - buf[index];
    buf[index] = load;
    index = (uint8_t)((index + 1) & 3);
    emaQ4 = emaQ4 + ((load * 16 - emaQ4) / 32);
    return sum / 4;
  }

  int32_t mean() const { return sum / 4; }
  int32_t slow() const { return emaQ4 >> 4; }

  // Alle Filterwerte auf eine Last setzen
  void set(int32_t load) {
    for (int32_t &p : buf) p = load;
    sum = 4 * load;
    emaQ4 = 16 * load;
  }

  // Last = (Rohwert - Tara) * Vorzeichen: Filterwerte auf neue Tara / neues Vorzeichen umrechnen
  // (nur mit gesperrtem ADC-Interrupt)
  void changeReference(int32_t tareOld, int32_t signOld, int32_t tareNew, int32_t signNew) {
    sum = 0;
    for (int32_t &p : buf) { p = (p * signOld + tareOld - tareNew) * signNew; sum += p; }
    emaQ4 = (emaQ4 * signOld + 16 * (tareOld - tareNew)) * signNew;
  }
};
