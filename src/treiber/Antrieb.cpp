/*
 * Antrieb.cpp - siehe Antrieb.h
 *
 * Schritterzeugung: PWM-Kanal am PUL-Pin, fester Takt 1 µs, Impulsbreite 5 µs.
 *   Die Periode (TOP) übernimmt der RP2350 erst am Periodenende, dadurch gibt es
 *   beim Beschleunigen keine zerschnittenen Impulse. Jede Periode beginnt mit dem
 *   Impuls; gezählt wird beim Beginn (Freigabe bzw. PWM-Überlauf-Interrupt).
 *
 * Alle Funktionen hier laufen auf Kern 1. Kern 0 greift nur über das Postfach
 * (sende/stopp) und die Ereignis-Warteschlange zu.
 */
#include "Antrieb.h"
#include "AnschlagWaechter.h"
#include "LastFilter.h"
#include "SensorWaechter.h"
#include <hardware/pwm.h>
#include <hardware/gpio.h>
#include <hardware/irq.h>
#include <hardware/clocks.h>
#include <hardware/sync.h>
#include <hardware/timer.h>
#include <hardware/structs/pwm.h>
#include <hardware/structs/iobank0.h>

namespace drive {

static const uint16_t PULSE_TICKS          = 5;       // 5 µs Impulsbreite (Treiber: >= 2,5 µs)
static const uint32_t DIR_SETUP_US      = 20;      // DIR so lange vor dem ersten Impuls setzen
static const float    F_MIN_HZ            = 16.0f;   // TOP max. 65535 bei 1 µs
static const float    F_MAX_HZ            = 20000.0f;
static const uint32_t SAMPLE_TIMEOUT_US = 20000;   // ohne Messwerte keine Bewegung
static const uint32_t RAMP_US            = 1000;    // Rampe 1000x pro Sekunde nachführen
static const uint32_t DEBOUNCE_MS         = 50;

// ---------------------------------------------------------------------------
// Zustand (Kern 1)
// ---------------------------------------------------------------------------
static uint8_t pPulse, pDir, pEna, pAlm, pStart, pStop;
static uint    slice = 0, channel = 0;
static bool    initOk = false;

static Param P;                                  // aktuelle Parameter

// Bewegung (mit Interrupts geteilt)
static volatile bool    running = false;
static volatile int32_t pos = 0;
static volatile int32_t target = 0;
static volatile int32_t direction = 1;            // +1 ab, -1 auf
static volatile StopReason   stopReason = StopReason::NONE;
static volatile StopReason   lastStop = StopReason::NONE;

// Rampe (nur loop1)
static float    vNow = 0.0f, vMax = 0.0f, vStart = 0.0f, acc = 100.0f;   // Schritte/s, Schritte/s²
static uint32_t lastRampUs = 0;

// Kraft (aus dem ADC-Interrupt)
static LoadFilter        loadFilter;                             // Mittel über 4 Werte und langsames Mittel (Bezug für den Kontakt)
static volatile int32_t  loadMean = 0;         // Last über Tara, Mittel über 4 Werte
static volatile bool     contactArmed = false;
static volatile int32_t  contactReference = 0;
static volatile uint32_t lastSampleUs = 0;
static volatile bool     samplesSeen = false;

// Sensorfehler (aus dem ADC-Interrupt), Meldung an Kern 0 aus loop1
static SensorGuard    sensor;                 // nur im ADC-Interrupt benutzt
static volatile uint8_t  sensorKind = SensorGuard::OK;   // 0 = in Ordnung (Simulation: immer 0)
static volatile int32_t  sensorRaw = 0;          // letzter Rohwert (für die Meldung)
static uint8_t           sensorReported = SensorGuard::OK;
static uint32_t          sensorOkMs = 0;

// Ablauf
static volatile State state = State::READY;
static int32_t startPos = 0, contactPos = 0, endPos = 0, endLoad = 0;
static StopReason   overReason = StopReason::NONE;
static StopReason    pressReason = StopReason::NONE;          // Ende des Pressens: ZIEL oder KRAFT
static int32_t  pressEndPos = 0;
static uint32_t holdStartMs = 0;
static bool     pressErrorAfterReturn = false;      // Kraft in der Anfahrt: nach der Rückfahrt als Fehler melden
static volatile bool referenced = false;
static volatile bool alarmActive = false;
static volatile bool enaOn = false;

// Taster
static bool     startOld = false;
static uint32_t startChangeMs = 0;
static bool     startDebounced = false;

// Postfach Kern 0 -> Kern 1
static Param              cmdParam;
static int32_t            cmdSteps = 0;
static volatile CommandType cmdType = CommandType::NONE;
static volatile bool      stopRequest = false;

// Aufzeichnung des Pressvorgangs Kern 1 -> Kern 0 (ein Erzeuger im ADC-Interrupt, ein Verbraucher)
static const uint32_t     SAMPLES_N = 8192;               // Zweierpotenz, ca. 4 s bei 2000 SPS (96 KB)
static PressSample              samples[SAMPLES_N];
static volatile uint32_t  sampleHead = 0, sampleTail = 0;
static volatile uint32_t  samplesLost = 0;
static volatile uint8_t   recordPhase = 0;         // 0 = aus, sonst PHASE_*

// Nachgiebigkeitsausgleich und Anschlagerkennung beim Drücken (nur im ADC-Interrupt benutzt,
// vor dem Start der Fahrt in pressDown() zurückgesetzt)
static volatile bool      compActive = false;
static DieStopGuard   dieStop;

// Simulation (Kern 1; Modell wird im ADC-Interrupt gelesen)
static const float SIM_TOOL_G_PER_STEP = 20.0f;   // Steifigkeit des virtuellen Werkzeugs
static int32_t     simTool = 0;                      // Position der Werkzeugoberkante (Schritte)
static int32_t     simTop = 0;                          // Oberkante des Werkstücks
static float       simInvPath = 1.0f;                     // 1 / (simTool - simTop)
static float       simFpeak = 0.0f;                    // Spitzenkraft dieser Pressung (g)
static volatile bool simPart = false;
static float       simCrackX = 2.0f;                      // Lage eines simulierten Risses (0..1, > 1 = kein Riss)
static uint32_t    simRandom = 1;

// Ereignisse Kern 1 -> Kern 0 (ein Erzeuger, ein Verbraucher)
static const uint32_t     EVENT_N = 8;
static Event           events[EVENT_N];
static volatile uint32_t  eventHead = 0, eventTail = 0;

// ---------------------------------------------------------------------------
// Hilfsfunktionen
// ---------------------------------------------------------------------------
static void report(EventType t, StopReason g, int32_t a = 0, int32_t b = 0, int32_t c = 0) {
  const uint32_t k = eventHead;
  if (k - eventTail >= EVENT_N) return;            // voll: verwerfen
  Event &e = events[k % EVENT_N];
  e.type = t; e.reason = g; e.a = a; e.b = b; e.c = c;
  __dmb();
  eventHead = k + 1;
}

// Kommen noch Messwerte? Zuerst den Zeitstempel lesen, dann die Uhr: Andersherum kann der
// ADC-Interrupt dazwischen einen neueren Zeitstempel setzen, die Differenz wird negativ und
// läuft (vorzeichenlos) über -> falscher Stopp "keine Messwerte".
static inline bool samplesStale() {
  if (!samplesSeen) return true;
  const uint32_t t = lastSampleUs;
  return (int32_t)(time_us_32() - t) > (int32_t)SAMPLE_TIMEOUT_US;
}

// logischer Pegel -> Pin (bei invertierter Verdrahtung umgekehrt)
static inline void setOutput(uint8_t pin, bool logical) {
  gpio_put(pin, logical != (P.inverted != 0));
}

// Wie gpio_set_outover(), aber ohne Funktionsaufruf in den Flash (wird aus Interrupts im RAM
// und von emergencyStop() auf Kern 0 benutzt; nur über den atomaren XOR-Alias)
static inline __attribute__((always_inline)) void pulseIdleLevel() {
  const uint32_t overrideBits = P.inverted ? GPIO_OVERRIDE_HIGH : GPIO_OVERRIDE_LOW;
  hw_write_masked(&io_bank0_hw->io[pPulse].ctrl, overrideBits << IO_BANK0_GPIO0_CTRL_OUTOVER_LSB,
                  IO_BANK0_GPIO0_CTRL_OUTOVER_BITS);
}

// ENA-Ausgang: Modus 1 = Optokoppler an schaltet den Motor AUS (übliche Logik), 2 = schaltet EIN
static void applyEna() {
  if (P.enaMode == 0) {
    gpio_set_dir(pEna, GPIO_IN);                         // nicht angeschlossen: hochohmig
    return;
  }
  gpio_set_dir(pEna, GPIO_OUT);
  const bool optoOn = (P.enaMode == 1) ? !enaOn : enaOn;
  setOutput(pEna, optoOn);
}

// ----- Simulation -----
static inline __attribute__((always_inline)) float simRandomF() {                       // xorshift32, 0..1
  simRandom ^= simRandom << 13;
  simRandom ^= simRandom >> 17;
  simRandom ^= simRandom << 5;
  return (simRandom >> 8) * (1.0f / 16777216.0f);
}

// Simulierte Last in Counts über Tara (aus dem ADC-Interrupt)
static int32_t __not_in_flash_func(simLoad)() {
  const int32_t p = pos;
  float g = 0.0f;
  if (simPart && p > simTop) {
    // Werkstück wird bis zur Werkzeugoberkante eingepresst: steiler Anstieg, dann flacher
    float x = (float)(p - simTop) * simInvPath;
    if (x > 1.0f) x = 1.0f;
    const float r = 1.0f - x;
    float s = 0.35f * x + 0.65f * (1.0f - r * r);
    // Einführspitze an der Fase (bei 8 % des Wegs, glatter Buckel)
    const float b = (x - 0.08f) * (1.0f / 0.06f);
    if (b > -1.0f && b < 1.0f) { const float q = 1.0f - b * b; s += P.simPeak * q * q; }
    // kleine, glatte Reibungs-Welligkeit (Dreieck, Periode 64 Schritte), am Ende 0
    const float triangle = 1.0f - (float)abs((int)(p & 63) - 32) * (1.0f / 16.0f);
    s += 0.004f * r * triangle;
    // simulierter Riss: Kraft fällt schlagartig um 15 % und erholt sich danach
    if (x > simCrackX) s *= 1.0f - 0.15f / (1.0f + 80.0f * (x - simCrackX));
    g += simFpeak * s;
  }
  if (p > simTool) g += SIM_TOOL_G_PER_STEP * (float)(p - simTool);
  g += P.simNoiseG * (simRandomF() + simRandomF() - 1.0f);
  const float c = g * P.countsPerGram;
  return (int32_t)(c >= 0.0f ? c + 0.5f : c - 0.5f);          // gerundet, ohne lroundf() aus dem Flash
}

// Neues virtuelles Werkstück mit etwas anderer Höhe und zufälliger Spitzenkraft
static void simInsertPart() {
  float height = P.simHeightMm * P.stepsPerMm * (0.97f + 0.06f * simRandomF());
  // nie über den Anfahrpunkt hinaus, sonst stößt der Eilgang schon auf das Werkstück
  if (P.pressApproach < 0 && height > -0.98f * (float)P.pressApproach) height = -0.98f * (float)P.pressApproach;
  float fmax = P.simFmaxG - 500.0f;                      // Platz für Werkzeugkontakt (ca. 16 Schritte) und Rauschen
  if (fmax < P.simFminG) fmax = P.simFminG;
  const float fpeak = P.simFminG + (fmax - P.simFminG) * simRandomF();
  // ein Anteil simCrackFraction der Pressungen bekommt einen Riss zwischen 30 und 80 % des Wegs
  const float crack = (simRandomF() < P.simCrackFraction) ? 0.3f + 0.5f * simRandomF() : 2.0f;
  const uint32_t irq = save_and_disable_interrupts();
  simCrackX = crack;
  simTop = simTool - (int32_t)lroundf(height < 1.0f ? 1.0f : height);
  simInvPath = 1.0f / (float)(simTool - simTop);
  simFpeak = fpeak;
  simPart = true;
  restore_interrupts(irq);
}

// Parameter übernehmen (nur im Stillstand)
static void applyParameters(const Param &newVal) {
  // Simulation eingeschaltet oder Werkzeugabstand geändert: virtuelles Werkzeug neu setzen
  const bool simStart = newVal.simulation && (!P.simulation || newVal.simToolMm != P.simToolMm);
  const uint32_t irq = save_and_disable_interrupts();    // ISR liest tara/maxCounts
  if (simStart) {                                        // virtuelles Werkzeug unter der aktuellen Position
    simTool = pos + (int32_t)lroundf(newVal.simToolMm * newVal.stepsPerMm);
    simPart = false;
    simRandom = time_us_32() | 1u;
  }
  // Lastfilter auf den neuen Bezug umrechnen: die Kontaktsuche startet direkt nach der Parameterübernahme
  if (newVal.simulation != P.simulation) loadFilter.set(newVal.simulation ? 0 : (sensorRaw - newVal.tare) * newVal.sign);
  else if (!newVal.simulation && samplesSeen) loadFilter.changeReference(P.tare, P.sign, newVal.tare, newVal.sign);
  loadMean = loadFilter.mean();
  P = newVal;
  restore_interrupts(irq);
  if (!initOk) return;
  pwm_set_output_polarity(slice, channel == PWM_CHAN_A && P.inverted, channel == PWM_CHAN_B && P.inverted);
  pulseIdleLevel();
  setOutput(pDir, P.dirDown);
  applyEna();
  if (P.almMode != 0) gpio_pull_up(pAlm);
}

static void setFrequency(float f) {
  if (f < F_MIN_HZ) f = F_MIN_HZ;
  if (f > F_MAX_HZ) f = F_MAX_HZ;
  uint32_t top = (uint32_t)(1.0e6f / f + 0.5f);          // Takte pro Periode (1 µs)
  if (top < (uint32_t)PULSE_TICKS + 3u) top = PULSE_TICKS + 3u;
  if (top > 65536u) top = 65536u;
  pwm_set_wrap(slice, (uint16_t)(top - 1u));             // wird am Periodenende übernommen
}

// Sofort anhalten. Aufrufbar aus loop1, PWM- und ADC-Interrupt (alle Kern 1).
static void __not_in_flash_func(halt)(StopReason s) {
  const uint32_t irq = save_and_disable_interrupts();
  if (running) {
    // Läuft gerade ein Impuls, ihn zu Ende ausgeben (max. 5 µs), damit der Treiber ihn sicher zählt
    const uint32_t t0 = time_us_32();
    while (pwm_get_counter(slice) < PULSE_TICKS && time_us_32() - t0 < 10) { }
    pulseIdleLevel();                                     // ab jetzt kein Impuls mehr am Pin
    hw_clear_bits(&pwm_hw->slice[slice].csr, PWM_CH0_CSR_EN_BITS);   // = pwm_set_enabled(false), ohne Flash
    // Überlauf passiert, aber noch nicht gezählt (PWM-Interrupt war blockiert)?
    if (pwm_hw->intr & (1u << slice)) {
      pwm_clear_irq(slice);
      if (pos != target) pos = pos + direction;
    }
    running = false;
    stopReason = s;
    lastStop = s;
  }
  restore_interrupts(irq);
}

static void __not_in_flash_func(pwmIsr)() {
  if (!(pwm_hw->ints & (1u << slice))) return;          // geteilter Interrupt: nicht unserer
  pwm_clear_irq(slice);
  if (!running) return;
  pos = pos + direction;                                  // ein neuer Impuls hat begonnen
  if (pos == target) halt(StopReason::TARGET);                // wartet, bis dieser letzte Impuls fertig ist
}

// Fahrt um 'schritte' (+ = ab) mit Höchstgeschwindigkeit vMaxMmS starten.
// 0 Schritte: sofort "Ziel erreicht" (ohne Bewegung).
static bool startMove(int32_t steps, float vMaxMmS) {
  if (running || !initOk) return false;
  if (steps == 0) { stopReason = StopReason::TARGET; return true; }
  if (P.stepsPerMm <= 0.0f) return false;
  if (P.enaMode != 0 && !enaOn) return false;
  if (steps > 0 && sensorKind != SensorGuard::OK) {   // Last unbekannt: nur Aufwärtsfahrten
    stopReason = StopReason::SENSOR;
    lastStop = StopReason::SENSOR;
    return false;
  }
  if (samplesStale()) {
    stopReason = StopReason::NO_SAMPLES;
    lastStop = StopReason::NO_SAMPLES;
    return false;
  }

  direction = (steps > 0) ? 1 : -1;
  setOutput(pDir, (direction > 0) ? P.dirDown : !P.dirDown);
  busy_wait_us_32(DIR_SETUP_US);

  vMax = vMaxMmS * P.stepsPerMm;
  if (vMax < F_MIN_HZ) vMax = F_MIN_HZ;
  if (vMax > F_MAX_HZ) vMax = F_MAX_HZ;
  acc = P.accMmS2 * P.stepsPerMm;
  if (acc < 10.0f) acc = 10.0f;
  vStart = sqrtf(acc);                                   // ca. Geschwindigkeit nach einem halben Schritt
  if (vStart < F_MIN_HZ) vStart = F_MIN_HZ;
  if (vStart > vMax) vStart = vMax;
  vNow = vStart;
  setFrequency(vNow);

  const uint32_t irq = save_and_disable_interrupts();
  target = pos + steps;
  stopReason = StopReason::NONE;
  pwm_set_counter(slice, 0);
  pwm_clear_irq(slice);
  running = true;
  gpio_set_outover(pPulse, GPIO_OVERRIDE_NORMAL);
  pwm_set_enabled(slice, true);                          // Impuls 1 beginnt sofort
  pos = pos + direction;
  if (pos == target) halt(StopReason::TARGET);
  restore_interrupts(irq);
  lastRampUs = time_us_32();
  return true;
}

// Trapezrampe: beschleunigen bis vMax, rechtzeitig vor dem Ziel abbremsen
static void updateRamp() {
  const uint32_t now = time_us_32();
  const uint32_t dtUs = now - lastRampUs;
  if (dtUs < RAMP_US) return;
  lastRampUs = now;
  const float dt = dtUs * 1.0e-6f;
  const int32_t remaining = (target - pos) * direction;          // verbleibende Schritte
  const float brakingDistance = vNow * vNow / (2.0f * acc);
  if ((float)remaining <= brakingDistance) vNow -= acc * dt;
  else if (vNow < vMax)        vNow += acc * dt;
  if (vNow < vStart) vNow = vStart;
  if (vNow > vMax)   vNow = vMax;
  const uint32_t irq = save_and_disable_interrupts();
  if (running) setFrequency(vNow);
  restore_interrupts(irq);
}

// Rückfahrt nach dem Kalibrieren: auf den Rückstellweg über dem Kontakt (0 = zur Startposition).
// Der Rückstellweg darf über der Startposition liegen, höchstens aber den nutzbaren Hub (strokeMm) über dem Kontakt.
static void returnStroke() {
  state = State::RETURN;
  int32_t target = startPos;
  if (P.calReturnSteps > 0) {
    int32_t r = P.calReturnSteps;
    const int32_t stroke = (int32_t)lroundf(P.strokeMm * P.stepsPerMm);
    if (r > stroke) r = stroke;
    target = contactPos - r;
  }
  if (!startMove(target - pos, P.vJogMmS)) {
    state = State::READY;
    report(EventType::CAL_ERROR, stopReason == StopReason::NONE ? StopReason::COMMAND : stopReason);
  }
}

// ----- Pressvorgang: Teilschritte -----
static void pressAbort(StopReason g) {
  recordPhase = 0;
  state = State::READY;
  report(EventType::PRESS_ERROR, g == StopReason::NONE ? StopReason::COMMAND : g, pos, 0);
}

static void pressReturn() {
  recordPhase = 0;
  state = State::PR_RETURN;
  if (!startMove(startPos - pos, P.vReturnMmS)) pressAbort(stopReason);
}

static void pressDown() {
  state = State::PR_PRESSING;
  recordPhase = PHASE_PRESSING;
  int32_t end = P.pressEnd;
  if (P.compQ20 > 0 && P.pressEndMax > P.pressEnd) {
    // Ausgleich: die Fahrt reicht bis zum größten Ausgleich, sampleIsr() hält am ausgeglichenen Ziel
    dieStop.start(pos);
    __dmb();
    compActive = true;
    end = P.pressEndMax;
  }
  if (!startMove(end - pos, P.vPressMmS)) { compActive = false; pressAbort(stopReason); }
}

// Reaktion auf das Ende einer Teilfahrt
static void runSequence() {
  if (running || state == State::READY) return;
  const StopReason g = stopReason;
  switch (state) {
    case State::MOVING:
      state = State::READY;
      report(EventType::MOVE_DONE, g, pos);
      break;

    case State::SEARCH:
      contactArmed = false;
      if (g == StopReason::CONTACT) {
        contactPos = pos;
        // Überlauf: bis Kontakt + N Schritte, die Maximalkraft stoppt vorher
        state = State::OVERTRAVEL;
        if (!startMove(P.overSteps, P.vSearchMmS)) {
          state = State::READY;
          report(EventType::CAL_ERROR, stopReason);
        }
      } else {
        state = State::READY;
        report(EventType::CAL_ERROR, g == StopReason::TARGET ? StopReason::NO_CONTACT : g);
      }
      break;

    case State::OVERTRAVEL:
      if (g == StopReason::TARGET || g == StopReason::FORCE) {
        endPos = pos;
        endLoad = loadMean;
        overReason = g;
        returnStroke();
      } else {
        state = State::READY;
        report(EventType::CAL_ERROR, g);
      }
      break;

    case State::RETURN:
      state = State::READY;
      if (g == StopReason::TARGET) {
        // Nullpunkt auf den Werkzeug-Endpunkt (erster Kontakt) legen
        const uint32_t irq = save_and_disable_interrupts();
        pos = pos - contactPos;
        simTool -= contactPos;                       // Simulation: Welt mitverschieben
        simTop -= contactPos;
        restore_interrupts(irq);
        referenced = true;
        report(EventType::CAL_DONE, overReason, contactPos - startPos, endPos - contactPos, endLoad);
      } else {
        report(EventType::CAL_ERROR, g);
      }
      break;

    // ----- Pressvorgang -----
    case State::PR_APPROACH:
      if (g == StopReason::TARGET) {
        pressDown();
      } else if (g == StopReason::FORCE) {
        pressErrorAfterReturn = true;                    // Werkstück höher als der Anfahrpunkt
        pressReason = g;
        pressReturn();
      } else {
        pressAbort(g);
      }
      break;

    case State::PR_PRESSING:
      compActive = false;
      if (g == StopReason::TARGET || g == StopReason::FORCE || g == StopReason::DIE_STOP) {
        pressReason = g;
        pressEndPos = pos;
        if (P.holdMs > 0) {
          state = State::PR_HOLDING;
          recordPhase = PHASE_HOLDING;
          stopReason = StopReason::NONE;                      // ab hier: Stopp-Befehl/Taster erkennen
          holdStartMs = millis();
        } else {
          pressReturn();
        }
      } else {
        pressAbort(g);
      }
      break;

    case State::PR_HOLDING:
      if (g != StopReason::NONE) pressAbort(g);
      else if (millis() - holdStartMs >= P.holdMs) pressReturn();
      break;

    case State::PR_RETURN:
      state = State::READY;
      if (g != StopReason::TARGET) {
        report(EventType::PRESS_ERROR, g, pos, 0);
      } else if (pressErrorAfterReturn) {
        report(EventType::PRESS_ERROR, pressReason, pos, 1);
      } else {
        report(EventType::PRESS_DONE, pressReason, pressEndPos);
      }
      break;

    default:
      state = State::READY;
      break;
  }
}

static void execute(CommandType t, int32_t steps, const Param &p) {
  const bool idle = !running && state == State::READY;
  if (idle) applyParameters(p);
  switch (t) {
    case CommandType::PARAM:
      break;

    case CommandType::ENA_ON:
    case CommandType::ENA_OFF:
      if (!idle) break;
      enaOn = (t == CommandType::ENA_ON);
      applyEna();
      break;

    case CommandType::ZERO:
      if (!idle) break;
      {
        const uint32_t irq = save_and_disable_interrupts();
        simTool -= pos;                              // Simulation: Welt mitverschieben
        simTop -= pos;
        pos = 0;
        restore_interrupts(irq);
      }
      referenced = true;
      break;

    case CommandType::MOVE:
      if (!idle) break;
      if (alarmActive) { report(EventType::MOVE_DONE, StopReason::ALARM, pos); break; }
      state = State::MOVING;
      if (!startMove(steps, P.vJogMmS)) {
        state = State::READY;
        report(EventType::MOVE_DONE, stopReason == StopReason::NONE ? StopReason::COMMAND : stopReason, pos);
      }
      break;

    case CommandType::CALIBRATE: {
      if (!idle) break;
      if (alarmActive) { report(EventType::CAL_ERROR, StopReason::ALARM); break; }
      referenced = false;
      simPart = false;                             // Simulation: Kalibrieren ohne Werkstück
      startPos = pos;
      contactReference = loadFilter.slow();                     // Last vor Fahrtbeginn (Werkzeug in der Luft)
      contactArmed = true;
      state = State::SEARCH;
      const int32_t travel = (int32_t)lroundf(P.strokeMm * P.stepsPerMm);
      if (!startMove(travel, P.vSearchMmS)) {
        contactArmed = false;
        state = State::READY;
        report(EventType::CAL_ERROR, stopReason == StopReason::NONE ? StopReason::COMMAND : stopReason);
      }
      break;
    }

    case CommandType::PRESS: {
      if (!idle) break;
      if (alarmActive) { report(EventType::PRESS_ERROR, StopReason::ALARM, pos, 0); break; }
      if (!referenced || P.pressEnd <= pos) { report(EventType::PRESS_ERROR, StopReason::COMMAND, pos, 0); break; }
      startPos = pos;
      pressReason = StopReason::NONE;
      pressErrorAfterReturn = false;
      if (P.simulation) simInsertPart();         // Simulation: neues Werkstück je Pressung
      if (pos < P.pressApproach && P.pressApproach < P.pressEnd) {
        state = State::PR_APPROACH;                   // Anfahrt bis zum Anfahrpunkt
        if (!startMove(P.pressApproach - pos, P.vApproachMmS)) pressAbort(stopReason);
      } else {
        pressDown();                                // schon unterhalb des Anfahrpunkts
      }
      break;
    }

    default:
      break;
  }
}

static void buttonsAndAlarm() {
  // STOPP-Taster (gegen GND, Pull-up): sofort, ohne Entprellen
  if (!gpio_get(pStop)) {
    if (running) halt(StopReason::BUTTON);
    contactArmed = false;
    if (!running && state != State::READY && stopReason == StopReason::NONE) stopReason = StopReason::BUTTON;
  }

  // START-Taster (gegen GND, Pull-up): entprellt, meldet nur; Kern 0 prüft und startet
  const bool start = !gpio_get(pStart);
  const uint32_t ms = millis();
  if (start != startOld) { startOld = start; startChangeMs = ms; }
  if (ms - startChangeMs >= DEBOUNCE_MS && start != startDebounced) {
    startDebounced = start;
    if (start) report(EventType::START_BUTTON, StopReason::NONE);
  }

  // Alarmausgang des Treibers (z. B. Schleppfehler, Überstrom)
  bool alarm = false;
  if (P.almMode == 1) alarm = !gpio_get(pAlm);
  else if (P.almMode == 2) alarm = gpio_get(pAlm);
  if (alarm && running) halt(StopReason::ALARM);
  if (alarm && !alarmActive) report(EventType::ALARM, StopReason::ALARM, pos);
  alarmActive = alarm;
}

// ---------------------------------------------------------------------------
// Öffentliche Funktionen (Kern 1)
// ---------------------------------------------------------------------------
void init(uint8_t pinPulse, uint8_t pinDir, uint8_t pinEna, uint8_t pinAlm,
          uint8_t pinStart, uint8_t pinStop) {
  pPulse = pinPulse; pDir = pinDir; pEna = pinEna; pAlm = pinAlm; pStart = pinStart; pStop = pinStop;

  gpio_init(pDir);   gpio_set_dir(pDir, GPIO_OUT);
  gpio_init(pEna);   gpio_set_dir(pEna, GPIO_IN);
  gpio_init(pAlm);   gpio_set_dir(pAlm, GPIO_IN);   gpio_pull_up(pAlm);
  gpio_init(pStart); gpio_set_dir(pStart, GPIO_IN); gpio_pull_up(pStart);
  gpio_init(pStop); gpio_set_dir(pStop, GPIO_IN); gpio_pull_up(pStop);

  // Der MOSFET-Pegelwandler leitet den Strom der Optokoppler-LED des HB808C (ca. 7-16 mA)
  // in den Pico-Pin -> 12 mA statt der voreingestellten 4 mA. Die Einstellung liegt im
  // Pad-Register und bleibt auch beim Umschalten von ENA zwischen Ein- und Ausgang erhalten.
  gpio_set_drive_strength(pPulse, GPIO_DRIVE_STRENGTH_12MA);
  gpio_set_drive_strength(pDir,  GPIO_DRIVE_STRENGTH_12MA);
  gpio_set_drive_strength(pEna,  GPIO_DRIVE_STRENGTH_12MA);

  // PUL zuerst fest auf Ruhepegel legen und erst dann der PWM übergeben: Sonst könnte der
  // PWM-Ausgang beim Einrichten (Vergleichswert gesetzt, Slice aus) kurz einen Impuls zeigen.
  // Erst startMove() schaltet den Pin wieder auf den PWM-Ausgang.
  pulseIdleLevel();
  gpio_set_function(pPulse, GPIO_FUNC_PWM);
  slice = pwm_gpio_to_slice_num(pPulse);
  channel = pwm_gpio_to_channel(pPulse);
  pwm_config c = pwm_get_default_config();
  pwm_config_set_clkdiv(&c, (float)clock_get_hz(clk_sys) / 1.0e6f);
  pwm_config_set_wrap(&c, 999);
  pwm_init(slice, &c, false);
  pwm_set_chan_level(slice, channel, PULSE_TICKS);
  initOk = true;
  applyParameters(P);

  pwm_clear_irq(slice);
  pwm_set_irq_enabled(slice, true);
  irq_add_shared_handler(PWM_IRQ_WRAP, pwmIsr, PICO_SHARED_IRQ_HANDLER_DEFAULT_ORDER_PRIORITY);
  irq_set_enabled(PWM_IRQ_WRAP, true);                   // auf Kern 1 (aufrufender Kern)
}

void step() {
  if (!initOk) return;

  if (stopRequest) {
    stopRequest = false;
    contactArmed = false;
    if (running) halt(StopReason::COMMAND);
    else if (state != State::READY) stopReason = StopReason::COMMAND;
  }

  const CommandType t = cmdType;
  if (t != CommandType::NONE) {
    __dmb();
    const Param p = cmdParam;
    const int32_t s = cmdSteps;
    __dmb();
    cmdType = CommandType::NONE;
    execute(t, s, p);
  }

  buttonsAndAlarm();

  // Sensorfehler an Kern 0 melden: Beginn sofort, Ende erst nach 500 ms ohne Fehler
  // (kein Flattern an der Übersteuerungsgrenze). report() nur hier, nie aus Interrupts.
  {
    const uint8_t sa = sensorKind;
    const uint32_t ms = millis();
    if (sa != SensorGuard::OK) {
      sensorOkMs = ms;
      if (sensorReported != sa) { sensorReported = sa; report(EventType::SENSOR, StopReason::SENSOR, sa, sensorRaw); }
    } else if (sensorReported != SensorGuard::OK && ms - sensorOkMs >= 500) {
      sensorReported = SensorGuard::OK;
      report(EventType::SENSOR, StopReason::NONE, SensorGuard::OK, sensorRaw);
    }
  }

  if (running) {
    if (samplesStale()) halt(StopReason::NO_SAMPLES);
    else updateRamp();
  }
  runSequence();
}

// Drücken mit Nachgiebigkeitsausgleich (aus sampleIsr, Abwärtsfahrt): am ausgeglichenen Ziel oder bei
// einem Kraftanstieg etwa so steil wie am Rahmen davor (Anschlag der Matrize) anhalten. m = Last (Mittel über 4).
static inline __attribute__((always_inline)) void checkCompensation(int32_t m) {
  const int32_t p = pos;
  const int32_t comp = (int32_t)(((int64_t)(m - P.compRef) * P.compQ20) >> 20);
  const int32_t remaining = P.pressEnd + comp - p;              // Schritte bis zum ausgeglichenen Ziel
  if (remaining <= 0) { halt(StopReason::TARGET); return; }
  if (dieStop.check(p, m, remaining, P.blockShort, P.blockLong)) halt(StopReason::DIE_STOP);
}

void __not_in_flash_func(sampleIsr)(uint32_t tMicros, int32_t counts) {
  lastSampleUs = tMicros;
  samplesSeen = true;
  // Sensor plausibel? In der Simulation kommt die Last aus dem Modell, der Rohwert zählt dann nicht.
  const uint8_t kind = sensor.check(counts);
  const uint8_t sf  = P.simulation ? (uint8_t)SensorGuard::OK : kind;
  sensorKind = sf;
  sensorRaw = counts;
  const int32_t load = P.simulation ? simLoad()                   // Simulation: Last aus der Position
                                    : (counts - P.tare) * P.sign;   // > 0 = Last
  const int32_t m = loadFilter.newVal(load);
  loadMean = m;

  const uint8_t phase = recordPhase;
  if (phase != 0) {
    const uint32_t k = sampleHead;
    if (k - sampleTail < SAMPLES_N) {
      PressSample &pr = samples[k & (SAMPLES_N - 1)];
      pr.tMicros = tMicros; pr.position = pos; pr.load = load; pr.phase = phase;
      __dmb();
      sampleHead = k + 1;
    } else {
      samplesLost = samplesLost + 1;
    }
  }

  if (running && direction > 0) {                                   // nur Abwärtsfahrten begrenzen
    if (sf != SensorGuard::OK) {
      halt(StopReason::SENSOR);                                    // Last unbekannt: sofort halt
    } else if (load >= P.maxCounts) {
      halt(StopReason::FORCE);
    } else if (contactArmed && m - contactReference >= P.contactCounts) {
      contactArmed = false;
      halt(StopReason::CONTACT);
    } else if (compActive) {
      checkCompensation(m);
    }
  }
}

// ---------------------------------------------------------------------------
// Öffentliche Funktionen (Kern 0)
// ---------------------------------------------------------------------------
bool send(CommandType type, int32_t steps, const Param &p) {
  if (cmdType != CommandType::NONE) return false;
  cmdParam = p;
  cmdSteps = steps;
  __dmb();
  cmdType = type;
  return true;
}

void stop() { stopRequest = true; }

// Notfall (Kern 1 hängt): nur Registerzugriffe über die atomaren Aliase, kein Warten auf Kern 1.
// Position und Zustand stimmen danach nicht mehr - nur vor einem Neustart verwenden.
void emergencyStop() {
  if (!initOk) return;
  pulseIdleLevel();                 // Pin sofort auf Ruhepegel, auch mitten im Impuls
  pwm_set_enabled(slice, false);
}

Status status() {
  Status s;
  s.state      = state;
  s.running       = running;
  s.referenced = referenced;
  s.alarm        = alarmActive;
  s.enaOn       = enaOn;
  s.position     = pos;
  s.loadCounts   = loadMean;
  s.lastStop = lastStop;
  s.sensor       = sensorKind;
  return s;
}

bool getEvent(Event &e) {
  const uint32_t end = eventTail;
  if (eventHead == end) return false;
  __dmb();
  e = events[end % EVENT_N];
  __dmb();
  eventTail = end + 1;
  return true;
}

bool getRecorded(PressSample &p) {
  const uint32_t end = sampleTail;
  if (sampleHead == end) return false;
  __dmb();
  p = samples[end & (SAMPLES_N - 1)];
  __dmb();
  sampleTail = end + 1;
  return true;
}

uint32_t recordingLost() { return samplesLost; }

bool busy() {
  return running || state != State::READY || cmdType != CommandType::NONE;
}

const char *stateText(State z) {
  switch (z) {
    case State::READY:    return "bereit";
    case State::MOVING:     return "Fahrt";
    case State::SEARCH:     return "Kontaktsuche";
    case State::OVERTRAVEL: return "Ueberlauf";
    case State::RETURN:   return "Rueckfahrt";
    case State::PR_APPROACH:  return "Presse: Anfahrt";
    case State::PR_PRESSING: return "Presse: Druecken";
    case State::PR_HOLDING:   return "Presse: Halten";
    case State::PR_RETURN:  return "Presse: Rueckfahrt";
  }
  return "?";
}

const char *stopText(StopReason s) {
  switch (s) {
    case StopReason::NONE:         return "-";
    case StopReason::TARGET:         return "Ziel erreicht";
    case StopReason::CONTACT:      return "Kontakt erkannt";
    case StopReason::FORCE:        return "Maximalkraft erreicht";
    case StopReason::ALARM:        return "Alarm vom Treiber";
    case StopReason::BUTTON:       return "STOPP-Taster";
    case StopReason::COMMAND:       return "Stopp-Befehl";
    case StopReason::NO_SAMPLES:    return "keine Messwerte";
    case StopReason::NO_CONTACT: return "kein Kontakt im Hub gefunden";
    case StopReason::SENSOR:       return "Sensorfehler (Messwert uebersteuert/eingefroren)";
    case StopReason::DIE_STOP:     return "Anschlag der Matrize";
  }
  return "?";
}

}  // namespace antrieb
