#include "geber.h"

#include <hardware/gpio.h>
#include <hardware/sync.h>
#include "konfig.h"
#include "meldung.h"
#include "treiber/Antrieb.h"

// Kern 0 schreibt aktiv/zeroRequest, Kern 1 schreibt die Zähler (je ein Schreiber, 32 Bit atomar)
static volatile bool     active = false;
static volatile bool     zeroRequest = false;
static volatile int32_t  counter = 0;        // Quadratur-Zählschritte (+ = A eilt B voraus)
static volatile uint32_t error = 0;         // unmögliche Übergänge (beide Spuren zugleich -> Schritt verpasst)

// nur Kern 1
static bool    core1Ready = false;
static uint8_t core1Old = 0;

// nur Kern 0
static int32_t  reported = 0;
static uint32_t reportedErrors = 0;
static uint32_t lastReportMs = 0;
static int32_t  motorStart = 0;

static const uint32_t REPORT_MS = 250;

static uint8_t level() {
  const uint32_t all = gpio_get_all();
  return (uint8_t)(((all >> PIN_ENCODER_A) & 1u) | (((all >> PIN_ENCODER_B) & 1u) << 1));
}

void encoderCore1Step() {
  if (!active) { core1Ready = false; return; }
  if (zeroRequest) {
    counter = 0;
    error = 0;
    zeroRequest = false;
  }
  const uint8_t s = level();
  if (!core1Ready) { core1Ready = true; core1Old = s; return; }
  if (s == core1Old) return;
  // Index = alt * 4 + neu, Zustand = B << 1 | A; vorwärts 00 -> 01 -> 11 -> 10 -> 00
  static const int8_t TABLE[16] = { 0, +1, -1, 0,  -1, 0, 0, +1,  +1, 0, 0, -1,  0, -1, +1, 0 };
  if ((core1Old ^ s) == 3u) error = error + 1;
  else counter = counter + TABLE[(core1Old << 2) | s];
  core1Old = s;
}

static void reportPosition(const char *title) {
  const int32_t z = counter;
  const uint32_t f = error;
  const int32_t m = drive::status().position - motorStart;
  const uint8_t s = level();
  msg.printf("# Geber%s%s: A=%u B=%u, %ld Zaehlschritte (= %.2f Striche), Fehler %lu, Motor %ld Schritte",
              title[0] ? " " : "", title, s & 1u, (s >> 1) & 1u, (long)z, z / 4.0, (unsigned long)f, (long)m);
  if (m != 0) msg.printf(", %.3f Zaehlschritte/Motorschritt", (double)z / (double)m);
  msg.println();
  reported = z;
  reportedErrors = f;
}

void encoderCommand(const char *a1) {
  if (a1 && strcmp(a1, "aus") == 0) {
    if (!active) { msg.println(F("# Geber: nicht aktiv.")); return; }
    reportPosition("Ende");
    active = false;
    return;
  }
  if (a1 && strcmp(a1, "0") == 0) {
    if (!active) { msg.println(F("# Geber: nicht aktiv ('enc' startet).")); return; }
    zeroRequest = true;
    motorStart = drive::status().position;
    reported = 0;
    reportedErrors = 0;
    msg.println(F("# Geber: Zaehler auf 0."));
    return;
  }
  if (a1) { msg.println(F("# Aufruf: enc | enc 0 | enc aus")); return; }
  if (active) { reportPosition("Stand"); return; }

  // Start: ohne internen Pull-down. RP2350-Erratum E9: ein eingeschalteter Pull-down kann den Pin nach
  // einem HIGH-Pegel bei ca. 2 V festhalten. Den LOW-Pegel liefert der 20k-Widerstand des Teilers nach GND;
  // ohne angeschlossenen Teiler sind die Eingänge offen und die Anzeige bedeutungslos.
  const uint8_t pins[2] = { PIN_ENCODER_A, PIN_ENCODER_B };
  for (uint8_t p : pins) {
    gpio_init(p);
    gpio_set_dir(p, GPIO_IN);
    gpio_disable_pulls(p);
  }
  motorStart = drive::status().position;
  reported = 0;
  reportedErrors = 0;
  zeroRequest = true;
  __dmb();
  active = true;
  lastReportMs = millis();
  const uint8_t s = level();
  msg.printf("# Geber-Test: EA+ -> GP%u, EB+ -> GP%u (je ueber 10k, 20k nach GND), GND -> EGND\n",
              PIN_ENCODER_A, PIN_ENCODER_B);
  msg.printf("#   Pegel jetzt: A=%u B=%u. Welle langsam genau 1 Umdrehung drehen:\n", s & 1u, (s >> 1) & 1u);
  msg.println(F("#   Zaehlschritte = 4 x Strichzahl. 'enc 0' = Null, 'enc' = Stand, 'enc aus' = Ende."));
  msg.println(F("#   Bei 'mot s <n>' zeigt das Verhaeltnis Zaehlschritte/Motorschritt, ob Encoder und Treiber zusammenpassen."));
}

void encoderStep() {
  if (!active) return;
  const uint32_t ms = millis();
  if (ms - lastReportMs < REPORT_MS) return;
  lastReportMs = ms;
  if (counter != reported || error != reportedErrors) reportPosition("");
}
