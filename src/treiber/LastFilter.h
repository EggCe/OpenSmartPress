/*
 * LastFilter.h - Kurzes (4 Werte) und langsames (ca. 32 Werte) Mittel der Last für die Kraftüberwachung
 *
 * Gefiltert wird die Last über Tara. Ändert sich Tara oder Vorzeichen, müssen die Filterwerte auf den neuen
 * Bezug umgerechnet werden (bezugWechseln): sonst vergleicht die Kontaktsuche direkt nach einer neuen Tara Werte
 * mit altem und neuem Nullpunkt - Kontakt in der Luft oder um die Taraänderung zu spät.
 *
 * neu() läuft im ADC-Interrupt (Kern 1): nur Ganzzahlen, inline. Ohne Arduino-Abhängigkeit (tests/host).
 */
#pragma once

#include <stdint.h>

struct LastFilter {
  int32_t          puf[4] = {0, 0, 0, 0};
  uint8_t          index  = 0;
  int32_t          summe  = 0;
  volatile int32_t emaQ4  = 0;          // langsames Mittel (x16), ca. 16 ms bei 2000 SPS

  // Neue Last; Rückgabe: Mittel über 4 Werte
  inline __attribute__((always_inline)) int32_t neu(int32_t last) {
    summe += last - puf[index];
    puf[index] = last;
    index = (uint8_t)((index + 1) & 3);
    emaQ4 = emaQ4 + ((last * 16 - emaQ4) / 32);
    return summe / 4;
  }

  int32_t mittel() const { return summe / 4; }
  int32_t langsam() const { return emaQ4 >> 4; }

  // Alle Filterwerte auf eine Last setzen
  void setzen(int32_t last) {
    for (int32_t &p : puf) p = last;
    summe = 4 * last;
    emaQ4 = 16 * last;
  }

  // Last = (Rohwert - Tara) * Vorzeichen: Filterwerte auf neue Tara / neues Vorzeichen umrechnen
  // (nur mit gesperrtem ADC-Interrupt)
  void bezugWechseln(int32_t taraAlt, int32_t vzAlt, int32_t taraNeu, int32_t vzNeu) {
    summe = 0;
    for (int32_t &p : puf) { p = (p * vzAlt + taraAlt - taraNeu) * vzNeu; summe += p; }
    emaQ4 = (emaQ4 * vzAlt + 16 * (taraAlt - taraNeu)) * vzNeu;
  }
};
