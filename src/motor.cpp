#include "motor.h"

#include <math.h>
#include "konfig.h"
#include "meldung.h"
#include "einstellungen.h"
#include "adc.h"
#include "auftraege.h"
#include "presse.h"
#include "treiber/SensorWaechter.h"

// Endpunkt in diesem Betrieb kalibriert? (Position ist nach einem Neustart unbekannt)
static bool endpointCurrent = false;

// Simulation ohne Motor: Kraftmodell auf Kern 1 (nur im RAM, nach dem Einschalten aus)
static bool simulation = false;
static SimSettings sim = {15.0f, 3.0f, 25000.0f, 35000.0f, 30.0f, 100.0f / 12.0f, 12.0f};

bool motorSimulation() { return simulation; }
const SimSettings &motorSimSettings() { return sim; }

static void simShow() {
  msg.printf("# Simulation %s:\n", simulation ? "AN" : "aus");
  msg.printf("#  werkzeug %8.2f  mm virtuelles Werkzeug unter der Position beim Einschalten\n", sim.toolMm);
  msg.printf("#  weg      %8.2f  mm Fuegeweg (Werkstueck ueber dem Werkzeug, max. %.1f mm)\n", sim.pathMm, PRESS_PATH_MAX_MM);
  msg.printf("#  fmin     %8.0f  g kleinste Spitzenkraft\n", sim.fminG);
  msg.printf("#  fmax     %8.0f  g groesste Spitzenkraft\n", sim.fmaxG);
  msg.printf("#  rauschen %8.0f  g Rauschen (+-)\n", sim.noiseG);
  msg.printf("#  riss     %8.1f  %% der Pressungen mit Riss\n", sim.crackPercent);
  msg.printf("#  spitze   %8.1f  %% Einfuehrspitze (Anteil der Spitzenkraft)\n", sim.peakPercent);
}

void motorSimParameter(const char *name, const char *value) {
  if (!name || strcmp(name, "par") == 0) { simShow(); return; }
  if (!value) { msg.println(F("# Aufruf: sim <name> <wert>   ('sim par' zeigt alle)")); return; }
  if (drive::busy()) { msg.println(F("# Antrieb faehrt - Simulation erst danach aendern ('x').")); return; }
  const float w = strtof(value, nullptr);
  bool ok = isfinite(w);
  const float oldTool = sim.toolMm;
  if      (strcmp(name, "werkzeug") == 0) { ok = ok && w >= 1.0f && w <= 45.0f;          if (ok) sim.toolMm = w; }
  else if (strcmp(name, "weg") == 0)      { ok = ok && w >= 0.1f && w <= PRESS_PATH_MAX_MM; if (ok) sim.pathMm = w; }
  else if (strcmp(name, "fmin") == 0)     { ok = ok && w >= 100.0f && w <= RATED_LOAD_G;   if (ok) sim.fminG = w; }
  else if (strcmp(name, "fmax") == 0)     { ok = ok && w >= 100.0f && w <= RATED_LOAD_G;   if (ok) sim.fmaxG = w; }
  else if (strcmp(name, "rauschen") == 0) { ok = ok && w >= 0.0f && w <= 2000.0f;        if (ok) sim.noiseG = w; }
  else if (strcmp(name, "riss") == 0)     { ok = ok && w >= 0.0f && w <= 100.0f;         if (ok) sim.crackPercent = w; }
  else if (strcmp(name, "spitze") == 0)   { ok = ok && w >= 0.0f && w <= 50.0f;          if (ok) sim.peakPercent = w; }
  else { msg.printf("# Unbekannter Simulationsparameter '%s' ('sim par' zeigt alle).\n", name); return; }
  if (!ok) { msg.printf("# Ungueltiger Wert fuer '%s' ('sim par' zeigt die Bereiche).\n", name); return; }
  if (sim.fmaxG < sim.fminG) {                    // min/max vertauscht: beide auf den neuen Wert
    if (strcmp(name, "fmin") == 0) sim.fmaxG = sim.fminG; else sim.fminG = sim.fmaxG;
  }
  if (simulation && sim.toolMm != oldTool) {
    endpointCurrent = false;                      // Welt hat sich geaendert
    msg.println(F("# Werkzeugabstand geaendert: virtuelles Werkzeug neu gesetzt - Hub neu kalibrieren."));
  }
  if (simulation) driveSend(drive::CommandType::PARAM, 0);
  msg.printf("# Simulation: %s = %s\n", name, value);
}

void motorSetSimulation(bool an) {
  if (an == simulation) {
    msg.println(simulation ? F("# Simulation ist bereits an ('sim aus' beendet).") : F("# Simulation ist aus ('sim an' startet)."));
    return;
  }
  if (drive::busy()) { msg.println(F("# Antrieb faehrt - erst 'x'.")); return; }
  if (an && mot.stepsPerMm <= 0.0f) {
    msg.println(F("# Fuer die Simulation zuerst Schritte pro mm setzen, z. B. 'mp spmm 320'."));
    return;
  }
  simulation = an;
  endpointCurrent = false;                        // Welt hat sich geaendert: Hub neu kalibrieren
  driveSend(drive::CommandType::PARAM, 0);
  if (an) {
    msg.printf("# SIMULATION an: kein Motor noetig, die Kraft wird aus der Position berechnet.\n"
                "#   Virtuelles Werkzeug %.0f mm unter der aktuellen Position, Werkstueck %.0f mm hoch,\n"
                "#   Spitzenkraft je Pressung zufaellig %.1f-%.1f kg ('sim par'). Jetzt 'Hub kalibrieren', dann pressen.\n",
                sim.toolMm, sim.pathMm, sim.fminG / 1000.0f, sim.fmaxG / 1000.0f);
  } else {
    msg.println(F("# Simulation aus: Kraft kommt wieder von der Waegezelle. Hub neu kalibrieren."));
  }
}

bool motorEndpointCurrent() {
  return endpointCurrent && mot.calValid;
}

double motorMaxForceG() {
  return (mot.maxForceG < RATED_LOAD_G) ? mot.maxForceG : RATED_LOAD_G;   // nie über Nennlast
}

float motorCompliance() {
  const float n = cfg.compliance1000 * 0.001f;
  return n <= COMPLIANCE_MAX_UM_N ? n : COMPLIANCE_MAX_UM_N;
}

// Nachgiebigkeitsausgleich beim Setzen: Der Rahmen (Spindel, Wägezelle, Matrize) federt unter der Setzkraft
// zurück, bei 2,6 µm/N und 250 N um 0,65 mm. Beim Kalibrieren stand am Endpunkt calForceG an, also wird das
// Ziel um (Kraft - calForceG) x Nachgiebigkeit tiefer gelegt; Kern 1 rechnet das je Messwert nach. Dazu die
// Anschlagerkennung (treiber/DieStopGuard.h): steigt die Kraft vor dem Ziel etwa so steil wie am Rahmen,
// steht der Presskopf auf der Matrize.
static void setCompensation(drive::Param &p) {
  p.compQ20 = 0;
  p.pressEndMax = mot.calEnd;
  const double absFactor = fabs((double)cfg.factor);
  const double compliance = motorCompliance();
  if (!(compliance > 0.0) || !(absFactor > 0.0) || !(mot.stepsPerMm > 0.0f) || !mot.calValid) return;
  const double stepsPerCountNm = compliance * 1e-3 * mot.stepsPerMm * N_PER_GRAM / absFactor;   // Schritte je Count
  const double q = stepsPerCountNm * 1048576.0;
  if (!(q >= 1.0) || q > 2.0e9) return;
  p.compQ20 = (int32_t)lround(q);
  p.compRef = (int32_t)lround(mot.calForceG * absFactor);
  const long extra = lround((double)(p.maxCounts - p.compRef) * stepsPerCountNm) + 1;
  if (extra > 0) p.pressEndMax = mot.calEnd + (int32_t)extra;
  p.blockShort = DieStopGuard::limitShort(stepsPerCountNm, mot.stepsPerMm);
  p.blockLong = DieStopGuard::limitLong(stepsPerCountNm, mot.stepsPerMm);
}

// Parameter für Kern 1; Kraftgrenzen aus aktueller Tara und Faktor in Counts umgerechnet
static drive::Param driveParam() {
  drive::Param p;
  p.stepsPerMm = mot.stepsPerMm;
  p.dirDown         = mot.dirDown;
  p.inverted    = mot.inverted;
  p.enaMode      = mot.enaMode;
  p.almMode      = mot.almMode;
  p.vSearchMmS      = mot.vSearchMmS;
  p.vJogMmS     = mot.vJogMmS;
  p.accMmS2       = mot.accMmS2;
  p.strokeMm         = mot.strokeMm;
  p.overSteps = mot.overSteps;
  p.calReturnSteps = (int32_t)lroundf(mot.calReturn100 * 0.01f * mot.stepsPerMm);
  const double absFactor = fabs((double)cfg.factor);
  p.tare          = (int32_t)lround(cfg.tare);
  p.sign    = (cfg.factor < 0.0f) ? -1 : 1;
  long k = lround(mot.contactG * absFactor);
  p.contactCounts = (int32_t)(k < 1 ? 1 : k);
  p.maxCounts     = (int32_t)lround(motorMaxForceG() * absFactor);
  // Pressvorgang: 0 = Werkzeug-Endpunkt, Ende = kalibrierter tatsächlicher Endpunkt
  p.pressApproach = -(int32_t)lroundf(pres.approachMm * mot.stepsPerMm);
  p.pressEnd    = mot.calEnd;
  p.vPressMmS     = pres.vPressMmS;
  p.vApproachMmS   = pres.vApproachMmS;
  p.vReturnMmS     = pres.vReturnMmS;
  p.holdMs        = pres.holdMs;
  setCompensation(p);
  p.simulation     = simulation ? 1 : 0;
  p.countsPerGram = (float)absFactor;
  p.simToolMm  = sim.toolMm;
  p.simHeightMm     = sim.pathMm;
  p.simFminG       = sim.fminG;
  p.simFmaxG       = sim.fmaxG;
  p.simNoiseG   = sim.noiseG;
  p.simCrackFraction  = sim.crackPercent / 100.0f;
  p.simPeak      = sim.peakPercent / 100.0f;
  return p;
}

int32_t motorPressEndMax() { return driveParam().pressEndMax; }

bool driveSend(drive::CommandType t, int32_t steps) {
  const uint32_t start = millis();
  while (!drive::send(t, steps, driveParam())) {
    if (millis() - start > 100) {
      msg.println(F("# FEHLER: Antrieb (Kern 1) nimmt keinen Befehl an."));
      return false;
    }
  }
  return true;
}

// Voraussetzungen für jede Bewegung (die Kraftüberwachung muss zuverlässig sein)
static bool driveCheck() {
  if (mot.stepsPerMm <= 0.0f) {
    msg.println(F("# Antrieb nicht eingerichtet: zuerst 'mp spmm <Schritte pro mm>' setzen."));
    return false;
  }
  if (!adsOk || !ads.isContinuous()) {
    msg.println(F("# ADC misst nicht - ohne Kraftueberwachung keine Bewegung ('init')."));
    return false;
  }
  if (!cfg.calibrated && !simulation) {               // Simulation rechnet mit dem aktuellen Faktor
    msg.println(F("# Waage nicht kalibriert - ohne gueltigen Faktor sind die Kraftgrenzen unsicher ('k <g>' oder 'f')."));
    return false;
  }
  if (ads.sampleRate() < 500.0f) {
    msg.println(F("# Datenrate unter 500 SPS - fuer schnelle Kraftueberwachung zuerst 'r 2000' einstellen."));
    return false;
  }
  if (jobRunning()) {
    msg.println(F("# Es laeuft ein Auftrag (Tara, Kalibrierung, Rauschtest) - erst abwarten oder 'x'."));
    return false;
  }
  if (drive::busy()) {
    msg.println(F("# Antrieb faehrt noch - Stopp mit 'x'."));
    return false;
  }
  if (drive::status().alarm) {
    msg.println(F("# Treiber meldet Alarm (ALM) - erst Ursache beheben."));
    return false;
  }
  // Einmal je Einschalten erinnern: ohne ENA hängt der Not-Halt allein an der Treiberversorgung
  static bool enaHint = false;
  if (mot.enaMode == 0 && !simulation && !enaHint) {
    enaHint = true;
    msg.println(F("# Hinweis: ENA nicht angeschlossen ('mp ena'). Der STOPP-Taster ist kein Not-Aus - ein"));
    msg.println(F("#   fest verdrahteter Not-Aus muss die Treiberversorgung bzw. ENA trennen (README, Antrieb)."));
  }
  return true;
}

static void driveCalibrate() {
  if (!driveCheck()) return;
  // Die Kontaktsuche fährt bis zu 'mp hub' nach unten: bei falscher Richtung oder falschen Schritten/mm ginge
  // die Fahrt ohne Kraftüberwachung nach oben bzw. viel weiter als gedacht. Deshalb erst nach der Prüfung.
  if (!(cfg.setupFlags & SETUP_DRIVE_CHECKED) && !simulation) {
    msg.println(F("# Antrieb noch nicht geprueft: Richtung und Weg im Einrichtungs-Assistenten (/einrichtung)"));
    msg.println(F("#   bestaetigen bzw. nach eigener Pruefung 'einr antrieb ok' und 's'."));
    return;
  }
  msg.printf("# Endpunkt-Kalibrierung: langsam ab (%.2f mm/s, max. %.1f mm) bis Lastaenderung > %.0f g,\n",
              mot.vSearchMmS, mot.strokeMm, mot.contactG);
  msg.printf("#   dann bis Kontakt + %ld Schritte oder %.1f kg, danach zurueck. Abbruch: 'x' oder STOPP-Taster.\n",
              (long)mot.overSteps, motorMaxForceG() / 1000.0);
  driveSend(drive::CommandType::CALIBRATE, 0);
}

void driveEvents() {
  drive::Event e;
  while (drive::getEvent(e)) {
    const double spmm = (mot.stepsPerMm > 0.0f) ? mot.stepsPerMm : 1.0;
    const double absFactor = fabs((double)cfg.factor);
    switch (e.type) {
      case drive::EventType::MOVE_DONE:
        msg.printf("# Antrieb: Fahrt beendet (%s), Position %.3f mm\n", drive::stopText(e.reason), e.a / spmm);
        break;

      case drive::EventType::CAL_DONE: {
        mot.calValid = 1;
        mot.calReason   = (e.reason == drive::StopReason::FORCE) ? 2 : 1;
        mot.calDepth   = e.a;
        mot.calEnd    = e.b;
        mot.calForceG  = (float)(e.c / absFactor);
        endpointCurrent = true;
        msg.println(F("# ============== Endpunkt-Kalibrierung fertig =============="));
        msg.printf("# Werkzeug-Endpunkt (Kontakt): %.3f mm unter der Startposition -> neuer Nullpunkt\n", e.a / spmm);
        msg.printf("# Tatsaechlicher Endpunkt:     +%ld Schritte (%.4f mm) nach dem Kontakt, %.2f kg\n",
                    (long)e.b, e.b / spmm, mot.calForceG / 1000.0);
        msg.printf("# Beendet durch:               %s\n",
                    mot.calReason == 2 ? "Maximalkraft erreicht" : "Ueberlauf (Schritte) erreicht");
        if (e.b > 0) {
          msg.printf("# Steifigkeit:                 %.2f kg/mm\n", (mot.calForceG / 1000.0) / (e.b / spmm));
        }
        if (mot.calReturn100 > 0) {
          const float r = fminf(mot.calReturn100 * 0.01f, mot.strokeMm);
          msg.printf("# Antrieb steht %.2f mm ueber dem Werkzeug-Endpunkt ('mp kalrueck'). Mit 's' speichern.\n", r);
        } else {
          msg.println(F("# Antrieb steht wieder auf der Startposition. Mit 's' speichern."));
        }
        msg.println(F("# =========================================================="));
        break;
      }

      case drive::EventType::CAL_ERROR:
        msg.printf("# Endpunkt-Kalibrierung abgebrochen: %s\n", drive::stopText(e.reason));
        if (e.reason == drive::StopReason::NO_CONTACT) {
          msg.printf("#   Innerhalb von %.1f mm keine Lastaenderung ueber %.0f g. Werkzeug, Weg und 'mp kontakt' pruefen.\n",
                      mot.strokeMm, mot.contactG);
        } else if (e.reason == drive::StopReason::FORCE) {
          msg.println(F("#   Maximalkraft schon vor dem Kontakt - Tara pruefen. Antrieb steht unten: mit 'mot auf <mm>' entlasten."));
        }
        msg.println(F("#   Der Antrieb steht an der Abbruchstelle."));
        break;

      case drive::EventType::START_BUTTON:
        msg.println(F("# START-Taster gedrueckt."));
        pressStart("START-Taster");           // Kalibrieren nur noch ueber Web/'mot kal'
        break;

      case drive::EventType::PRESS_DONE:
      case drive::EventType::PRESS_ERROR:
        pressEvent(e);
        break;

      case drive::EventType::SENSOR:
        if (e.a == SensorGuard::OK) {
          msg.println(F("# Sensor wieder plausibel - Abwaertsfahrten wieder moeglich."));
        } else {
          msg.printf("# !!! SENSORFEHLER: Messwert %s (Rohwert %ld) - Abwaertsfahrten gestoppt und gesperrt.\n",
                      e.a == SensorGuard::CLIPPED ? "am Anschlag" : "eingefroren", (long)e.b);
          msg.println(F("#   Waegezelle, Verdrahtung und Brueckenspeisung pruefen. Entlasten mit 'mot auf <mm>' bleibt moeglich."));
        }
        break;

      case drive::EventType::ALARM:
        msg.println(F("# !!! Alarm vom Schrittmotortreiber (ALM) - Fahrt gestoppt. Ursache pruefen (Schleppfehler, Ueberstrom)."));
        break;

      default:
        break;
    }
  }
}

static void motorStatus() {
  const drive::Status s = drive::status();
  const double spmm = (mot.stepsPerMm > 0.0f) ? mot.stepsPerMm : 1.0;
  const double absFactor = fabs((double)cfg.factor);
  msg.println(F("# ---------------- Antrieb ----------------"));
  msg.printf("# Zustand:        %s%s\n", drive::stateText(s.state), s.alarm ? ", ALARM vom Treiber" : "");
  if (mot.stepsPerMm > 0.0f) {
    msg.printf("# Position:       %.4f mm (%ld Schritte) %s\n", s.position / spmm, (long)s.position,
                s.referenced ? "ab Werkzeug-Endpunkt" : "relativ, noch nicht kalibriert");
  } else {
    msg.println(F("# Position:       - (nicht eingerichtet: 'mp spmm')"));
  }
  msg.printf("# Last:           %.2f kg (Mittel ueber 4 Werte)\n", s.loadCounts / absFactor / 1000.0);
  msg.printf("# Letzter Stopp:  %s\n", drive::stopText(s.lastStop));
  if (s.sensor != SensorGuard::OK) {
    msg.printf("# SENSORFEHLER:   Messwert %s - keine Abwaertsfahrt moeglich\n",
                s.sensor == SensorGuard::CLIPPED ? "am Anschlag" : "eingefroren");
  }
  if (mot.enaMode) msg.printf("# Motorstrom:     %s\n", s.enaOn ? "ein" : "aus ('mot ein')");
  if (mot.calValid) {
    msg.printf("# Kalibrierung:   Kontakt %.3f mm unter Start, Endpunkt +%ld Schritte bei %.2f kg (%s)\n",
                mot.calDepth / spmm, (long)mot.calEnd, mot.calForceG / 1000.0,
                mot.calReason == 2 ? "Maximalkraft" : "Schritte");
  } else {
    msg.println(F("# Kalibrierung:   noch keine ('mot kal' oder START-Taster)"));
  }
  if (simulation) msg.println(F("# SIMULATION aktiv: Kraft wird berechnet ('sim aus' beendet)."));
  msg.println(F("# Parameter mit 'mp', Befehle mit 'h'."));
}

void motorCommand(const char *a1, const char *a2) {
  if (!a1 || strcmp(a1, "status") == 0) { motorStatus(); return; }
  if (strcmp(a1, "stop") == 0 || strcmp(a1, "x") == 0) { drive::stop(); msg.println(F("# Antrieb: STOPP.")); return; }
  if (strcmp(a1, "kal") == 0) { driveCalibrate(); return; }
  if (strcmp(a1, "ein") == 0 || strcmp(a1, "aus") == 0) {
    if (mot.enaMode == 0) { msg.println(F("# ENA nicht benutzt ('mp ena 1' bzw. 'mp ena 2')."));  return; }
    if (drive::busy()) { msg.println(F("# Antrieb faehrt - erst 'x'.")); return; }
    const bool on = strcmp(a1, "ein") == 0;
    if (driveSend(on ? drive::CommandType::ENA_ON : drive::CommandType::ENA_OFF, 0))
      msg.println(on ? F("# Motorstrom ein.") : F("# Motorstrom aus (Motor frei drehbar)."));
    return;
  }
  if (strcmp(a1, "null") == 0) {
    if (drive::busy()) { msg.println(F("# Antrieb faehrt - erst 'x'.")); return; }
    if (driveSend(drive::CommandType::ZERO, 0)) {
      endpointCurrent = false;                  // Bezug zum kalibrierten Endpunkt ist weg
      msg.println(F("# Aktuelle Position ist jetzt 0. Hub vor dem Pressen neu kalibrieren."));
    }
    return;
  }
  const bool from = strcmp(a1, "ab") == 0, up = strcmp(a1, "auf") == 0, stepMove = strcmp(a1, "s") == 0;
  if (from || up || stepMove) {
    const float w = a2 ? strtof(a2, nullptr) : 0.0f;
    int32_t steps;
    if (stepMove) {
      steps = (int32_t)lroundf(w);                 // Schritte, + = ab
    } else {
      if (!(w > 0.0f) || w > mot.strokeMm) { msg.printf("# Aufruf: mot %s <mm>  (0 < mm <= %.1f)\n", a1, mot.strokeMm); return; }
      steps = (int32_t)lroundf(w * mot.stepsPerMm) * (from ? 1 : -1);
    }
    if (steps == 0) { msg.println(F("# Weg ist 0 Schritte.")); return; }
    if (!driveCheck()) return;
    msg.printf("# Antrieb: %s %.3f mm (%ld Schritte) mit %.2f mm/s\n", steps > 0 ? "ab" : "auf",
                fabs(steps / (double)mot.stepsPerMm), (long)labs(steps), mot.vJogMmS);
    driveSend(drive::CommandType::MOVE, steps);
    return;
  }
  msg.println(F("# Aufruf: mot [status|kal|stop|ab <mm>|auf <mm>|s <schritte>|null|ein|aus]"));
}

void motorParameter(const char *name, const char *value) {
  if (!name) {
    msg.println(F("# ---------------- Antrieb-Parameter ('mp <name> <wert>', danach 's') ----------------"));
    msg.printf("#  spmm    %10.3f  Schritte pro mm (Mikroschritt x Uebersetzung / Spindelsteigung), 0 = gesperrt\n", mot.stepsPerMm);
    msg.printf("#  dir     %10u  DIR-Pegel fuer 'ab' (Rechtslauf); falsche Richtung -> umschalten\n", mot.dirDown);
    msg.printf("#  inv     %10u  1 = PUL/DIR/ENA invertiert (Pin LOW = Opto an; Steuerplatine: 0)\n", mot.inverted);
    msg.printf("#  ena     %10u  0 = ENA unbenutzt, 1 = Opto an schaltet Motor aus, 2 = Opto an schaltet Motor ein\n", mot.enaMode);
    msg.printf("#  alm     %10u  0 = Alarmeingang aus, 1 = Alarm bei LOW, 2 = Alarm bei HIGH\n", mot.almMode);
    msg.printf("#  vsuch   %10.3f  mm/s Kontaktsuche und Ueberlauf\n", mot.vSearchMmS);
    msg.printf("#  vfahrt  %10.3f  mm/s Tippbetrieb und Rueckfahrt\n", mot.vJogMmS);
    msg.printf("#  acc     %10.1f  mm/s^2 Beschleunigung\n", mot.accMmS2);
    msg.printf("#  hub     %10.1f  mm maximaler Suchweg (nutzbarer Hub)\n", mot.strokeMm);
    msg.printf("#  ueber   %10ld  Schritte Ueberlauf nach dem Kontakt\n", (long)mot.overSteps);
    msg.printf("#  kalrueck %9.2f  mm ueber dem Werkzeug-Endpunkt nach dem Kalibrieren (0 = zur Startposition, max. hub)\n",
                mot.calReturn100 * 0.01f);
    msg.printf("#  kontakt %10.0f  g Lastaenderung, die als Kontakt gilt\n", mot.contactG);
    msg.printf("#  fmax    %10.0f  g Maximalkraft, Abwaertsfahrt stoppt sofort (wirksam: %.0f g)\n", mot.maxForceG, motorMaxForceG());
    msg.printf("#  anfahrt %10.2f  mm ueber dem Werkzeug-Endpunkt: bis hier Eilgang, danach Pressgeschwindigkeit (max. %.1f)\n",
                pres.approachMm, PRESS_PATH_MAX_MM);
    msg.printf("#  vpress  %10.3f  mm/s Pressgeschwindigkeit\n", pres.vPressMmS);
    msg.printf("#  halt    %10lu  ms Haltezeit am Endpunkt\n", (unsigned long)pres.holdMs);
    msg.printf("#  nachg   %10.3f  um/N Nachgiebigkeitsausgleich beim Setzen (Steifigkeitspruefung, 0 = aus, max. %.0f)\n",
                motorCompliance(), COMPLIANCE_MAX_UM_N);
    msg.printf("#  vanfahrt %9.2f  mm/s Pressen: Anfahrt bis zum Anfahrpunkt\n", pres.vApproachMmS);
    msg.printf("#  vrueck  %10.2f  mm/s Pressen: Rueckfahrt\n", pres.vReturnMmS);
    if (mot.stepsPerMm > 0.0f) {
      msg.printf("# Schrittfrequenz: Suche %.0f Hz, Fahrt %.0f Hz (erlaubt 16..20000 Hz)\n",
                  mot.vSearchMmS * mot.stepsPerMm, mot.vJogMmS * mot.stepsPerMm);
    }
    return;
  }
  if (drive::busy()) { msg.println(F("# Antrieb faehrt - Parameter erst danach aendern ('x')."));  return; }
  if (!value) { msg.println(F("# Aufruf: mp <name> <wert>   ('mp' zeigt alle Parameter)")); return; }
  const float w = strtof(value, nullptr);
  bool ok = isfinite(w);
  const float oldSpmm = mot.stepsPerMm;
  const uint8_t oldDir = mot.dirDown, oldInv = mot.inverted;
  if      (strcmp(name, "spmm") == 0)    { ok = ok && w >= 0.0f && w <= 100000.0f; if (ok) mot.stepsPerMm = w; }
  else if (strcmp(name, "dir") == 0)     { ok = ok && (w == 0.0f || w == 1.0f);   if (ok) mot.dirDown = (uint8_t)w; }
  else if (strcmp(name, "inv") == 0)     { ok = ok && (w == 0.0f || w == 1.0f);   if (ok) mot.inverted = (uint8_t)w; }
  else if (strcmp(name, "ena") == 0)     { ok = ok && w >= 0.0f && w <= 2.0f && w == floorf(w); if (ok) mot.enaMode = (uint8_t)w; }
  else if (strcmp(name, "alm") == 0)     { ok = ok && w >= 0.0f && w <= 2.0f && w == floorf(w); if (ok) mot.almMode = (uint8_t)w; }
  else if (strcmp(name, "vsuch") == 0)   { ok = ok && w >= 0.01f && w <= 20.0f;   if (ok) mot.vSearchMmS = w; }
  else if (strcmp(name, "vfahrt") == 0)  { ok = ok && w >= 0.1f && w <= 50.0f;    if (ok) mot.vJogMmS = w; }
  else if (strcmp(name, "acc") == 0)     { ok = ok && w >= 1.0f && w <= 1000.0f;  if (ok) mot.accMmS2 = w; }
  else if (strcmp(name, "hub") == 0)     { ok = ok && w >= 1.0f && w <= 45.0f;    if (ok) mot.strokeMm = w; }
  else if (strcmp(name, "kalrueck") == 0) { ok = ok && w >= 0.0f && w <= CAL_RETURN_MAX_MM; if (ok) mot.calReturn100 = (uint16_t)lroundf(w * 100.0f); }
  else if (strcmp(name, "ueber") == 0)   { ok = ok && w >= 0.0f && w <= 10000.0f; if (ok) mot.overSteps = (int32_t)lroundf(w); }
  else if (strcmp(name, "kontakt") == 0) { ok = ok && w >= 5.0f && w <= 5000.0f;  if (ok) mot.contactG = w; }
  else if (strcmp(name, "fmax") == 0)    { ok = ok && w >= 100.0f && w <= RATED_LOAD_G; if (ok) mot.maxForceG = w; }
  else if (strcmp(name, "anfahrt") == 0) { ok = ok && w >= 0.0f && w <= PRESS_PATH_MAX_MM; if (ok) pres.approachMm = w; }
  else if (strcmp(name, "vpress") == 0)  { ok = ok && w >= 0.01f && w <= 20.0f;   if (ok) pres.vPressMmS = w; }
  else if (strcmp(name, "halt") == 0)    { ok = ok && w >= 0.0f && w <= 60000.0f; if (ok) pres.holdMs = (uint32_t)lroundf(w); }
  else if (strcmp(name, "vanfahrt") == 0) { ok = ok && w >= PRESS_V_MIN_MMS && w <= PRESS_V_MAX_MMS; if (ok) pres.vApproachMmS = w; }
  else if (strcmp(name, "nachg") == 0)   { ok = ok && w >= 0.0f && w <= COMPLIANCE_MAX_UM_N; if (ok) cfg.compliance1000 = (uint16_t)lroundf(w * 1000.0f); }
  else if (strcmp(name, "vrueck") == 0)  { ok = ok && w >= PRESS_V_MIN_MMS && w <= PRESS_V_MAX_MMS; if (ok) pres.vReturnMmS = w; }
  else { msg.printf("# Unbekannter Parameter '%s' ('mp' zeigt alle).\n", name); return; }
  if (!ok) { msg.printf("# Ungueltiger Wert fuer '%s' ('mp' zeigt die Bereiche).\n", name); return; }
  if (strcmp(name, "hub") == 0 || strcmp(name, "spmm") == 0) {   // altes Ergebnis passt nicht mehr
    mot.calValid = 0;
    endpointCurrent = false;
  }
  if ((cfg.setupFlags & SETUP_DRIVE_CHECKED) &&
      (mot.stepsPerMm != oldSpmm || mot.dirDown != oldDir || mot.inverted != oldInv)) {
    cfg.setupFlags &= (uint8_t)~SETUP_DRIVE_CHECKED;          // Richtung/Weg gelten nicht mehr als geprüft
    msg.println(F("# Richtung bzw. Schritte/mm geaendert: Antrieb neu pruefen (Einrichtung, 'einr antrieb ok')."));
  }
  driveSend(drive::CommandType::PARAM, 0);
  msg.printf("# %s = %s (mit 's' speichern)\n", name, value);
  if (mot.stepsPerMm > 0.0f) {
    const float fs = mot.vSearchMmS * mot.stepsPerMm, ff = mot.vJogMmS * mot.stepsPerMm;
    if (fs < 16.0f) msg.printf("# Hinweis: Suchgeschwindigkeit ergibt nur %.1f Hz, es werden 16 Hz gefahren.\n", fs);
    if (ff > 20000.0f) msg.printf("# Hinweis: Fahrgeschwindigkeit ergibt %.0f Hz, begrenzt auf 20000 Hz.\n", ff);
  }
}
