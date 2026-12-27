#include "befehle.h"

#include <math.h>
#include "konfig.h"
#include "meldung.h"
#include "einstellungen.h"
#include "adc.h"
#include "filter.h"
#include "auftraege.h"
#include "usb_ausgabe.h"
#include "motor.h"
#include "geber.h"
#include "watchdog.h"
#include "version.h"
#include "presse.h"
#include "sitzungen.h"
#include "web/livedaten.h"
#include "web/wlan.h"

// Serielle Eingabe
static char    line[COMMAND_MAX_LENGTH];
static uint8_t lineLen = 0;

static bool is(const char *cmd, const char *a, const char *b) {
  return strcmp(cmd, a) == 0 || strcmp(cmd, b) == 0;
}

static void showHelp() {
  msg.println(F("# ---------------- Befehle (Kurzform / Langform) ----------------"));
  msg.println(F("#  h | hilfe              diese Hilfe"));
  msg.println(F("#  i | info               aktuelle Einstellungen und Status"));
  msg.println(F("#      cfg                #CFG-Zeile (Umrechnungsgroessen) senden"));
  msg.println(F("#  t | tara [n]           Nullpunkt aus n Messungen (Standard: ca. 2 s)"));
  msg.println(F("#  k | kal <g> [n]        Kalibrieren mit bekanntem Gewicht in Gramm"));
  msg.println(F("#  f | faktor <c/g>       Kalibrierfaktor direkt setzen (Counts pro Gramm)"));
  msg.println(F("#  r | rate <sps>         Datenrate: 2.5 5 10 15 25 30 50 60 100 500 1000 2000 3750 7500 15000 30000"));
  msg.println(F("#                         (Stufen bei 7,68-MHz-Quarz; mit 8 MHz je x1,0417, z. B. 2000 -> 2083 SPS)"));
  msg.println(F("# fl | filter <s>         Glaettung: gleitender Mittelwert ueber s Sekunden (0..60, 0 = aus)"));
  msg.println(F("#  m | modus <0..4>       0 aus, 1 lesbar, 2 CSV (Rohwerte), 3 Plotter, 4 binaer"));
  msg.println(F("#  n | rausch [n]         Rauschanalyse ueber n Messungen (Standard: ca. 5 s)"));
  msg.println(F("# nv | rauschvergleich [s] [sps ...]"));
  msg.println(F("#                         Rauschanalyse fuer mehrere Datenraten, je s Sekunden"));
  msg.println(F("#                         (Standard: 3 s; 100 500 1000 2000 3750 7500 15000 30000)"));
  msg.println(F("#  d | reg                Registerdump des ADS1256"));
  msg.println(F("#  c | selfcal            Selbstkalibrierung des ADC (Offset + Gain)"));
  msg.println(F("#  s | speichern          Tara, Faktor und Einstellungen im Flash ablegen"));
  msg.println(F("#  w | werk ja            Werkseinstellungen laden und speichern"));
  msg.println(F("#  x | stop               laufenden Auftrag abbrechen bzw. Ausgabe aus"));
  msg.println(F("#      init               ADS1256 neu initialisieren"));
  msg.println(F("#      ws <s>             Dauer der Live-Statistik im Web (0.5..60 s)"));
  msg.println(F("#      mot                Antrieb: Status"));
  msg.println(F("#      mot kal            Hub kalibrieren (Endpunkt-Kalibrierung, nach jedem Einschalten noetig)"));
  msg.println(F("#      pr                 Pressung starten (wie START-Taster); 'pr x' bricht ab"));
  msg.println(F("#      sim [an|aus]       Simulation ohne Motor: Kraft wird aus der Position berechnet"));
  msg.println(F("#      sim par | sim <name> <wert>  Simulationsparameter (werkzeug weg fmin fmax rauschen riss spitze)"));
  msg.println(F("#      sit                Sitzungen anzeigen; sit neu <Name> | wahl <Nr> | zu | loeschen <Nr> ja"));
  msg.println(F("#      sit pl <Nr> ja     Pressung <Nr> der aktiven Sitzung loeschen (Nummer wird nicht neu vergeben)"));
  msg.println(F("#      mot ab|auf <mm>    Tippbetrieb; 'mot s <n>' = n Schritte (+ ab)"));
  msg.println(F("#      mot null|ein|aus   Position 0 setzen / Motorstrom ein / aus"));
  msg.println(F("#      mot stop           anhalten (auch 'x' und STOPP-Taster)"));
  msg.println(F("#      mp [name wert]     Antrieb- und Press-Parameter anzeigen bzw. setzen (anfahrt, vpress, vanfahrt, vrueck, halt, kalrueck, nachg ...)"));
  msg.println(F("#      einr               Stand der Einrichtung (Assistent: Webseite /einrichtung)"));
  msg.println(F("#      einr antrieb ok    Richtung und Weg des Antriebs als geprueft markieren (sonst kein 'mot kal'/Pressen)"));
  msg.println(F("#      einr fertig | neu  Einrichtung abschliessen / zuruecksetzen (danach 's')"));
  msg.println(F("#      enc [0|aus]        Encoder-Test: EA+/EB+ ueber Teiler an GP10/GP11 mitzaehlen"));
  msg.println(F("#      wlan [an|aus]      WLAN-Status bzw. ein-/ausschalten"));
  msg.println(F("#                         ('wlan aus' fuer Rauschmessungen ohne Funk; danach nur per USB wieder an)"));
  msg.println(F("#      wlan netz <SSID>   WLAN-Zugangsdaten vorbereiten (Gross-/Kleinschreibung zaehlt) ..."));
  msg.println(F("#      wlan pw <Passwort> ... Passwort (leer = offenes Netz), 'wlan name <name>' = Geraetename"));
  msg.println(F("#      wlan ok            ... speichern und verbinden (sonst Webseite /wlan bzw. Hotspot)"));
  msg.println(F("#      wlan hotspot [aus] Einrichtungs-Hotspot oeffnen/schliessen (auch: START+STOPP beim Einschalten)"));
  msg.println(F("#      wlan vergessen ja  WLAN-Zugangsdaten loeschen, Hotspot oeffnen"));
  msg.println(F("#      wd                 Watchdog-Status, Grund des letzten Neustarts, Stapelbelegung"));
  msg.println(F("#      wd test 0|1        Kern 0 bzw. 1 absichtlich aufhaengen (Watchdog pruefen, loest Neustart aus)"));
  msg.println(F("# Ablauf: Zelle entlasten -> 't' -> Gewicht auflegen -> 'k 5000' -> 's'"));
  msg.println(F("# ---------------------------------------------------------------"));
}

// Befehl 'einr': Stand der Erstinbetriebnahme (Einrichtungs-Assistent /einrichtung)
static void setupCommand(const char *a1, const char *a2) {
  if (!a1) {
    const WifiState w = wifiStatus();
    msg.println(F("# ---------------- Einrichtung ----------------"));
    msg.printf("# 1 WLAN:              %s\n", w.connected ? "verbunden" : (w.credentials ? "nicht verbunden" : "keine Zugangsdaten"));
    msg.printf("# 2 Waage kalibriert:  %s (Datenrate %.0f SPS%s)\n", cfg.calibrated ? "ja" : "NEIN", ads.sampleRate(),
                ads.sampleRate() < 500.0f ? ", fuer den Antrieb mind. 500" : "");
    msg.printf("# 3 Antrieb:           %s\n", mot.stepsPerMm > 0.0f ? "eingestellt" : "NICHT eingestellt ('mp spmm')");
    msg.printf("# 4 Antrieb geprueft:  %s\n", (cfg.setupFlags & SETUP_DRIVE_CHECKED) ? "ja" : "NEIN ('einr antrieb ok')");
    msg.printf("# 5 Hub kalibriert:    %s\n", motorEndpointCurrent() ? "ja (seit dem Einschalten)" :
                                                (mot.calValid ? "frueher ja, seit dem Einschalten nicht" : "NEIN ('mot kal')"));
    msg.printf("# Abgeschlossen:       %s\n", (cfg.setupFlags & SETUP_DONE) ? "ja" : "NEIN ('einr fertig')");
    return;
  }
  if (drive::busy()) { msg.println(F("# Antrieb faehrt - erst danach ('x').")); return; }
  if (strcmp(a1, "antrieb") == 0 && a2 && strcmp(a2, "ok") == 0) {
    if (mot.stepsPerMm <= 0.0f) { msg.println(F("# Erst Schritte pro mm einstellen ('mp spmm').")); return; }
    cfg.setupFlags |= SETUP_DRIVE_CHECKED;
    msg.println(F("# Antrieb geprueft: Richtung und Weg bestaetigt (mit 's' speichern)."));
    return;
  }
  if (strcmp(a1, "fertig") == 0) {
    const char *missing = !cfg.calibrated ? "Waage kalibrieren ('k <g>')"
                      : mot.stepsPerMm <= 0.0f ? "Antrieb einstellen ('mp spmm')"
                      : !(cfg.setupFlags & SETUP_DRIVE_CHECKED) ? "Antrieb pruefen ('einr antrieb ok')"
                      : !mot.calValid ? "Hub kalibrieren ('mot kal')" : nullptr;
    if (missing) { msg.printf("# Einrichtung noch nicht vollstaendig: %s.\n", missing); return; }
    cfg.setupFlags |= SETUP_DONE;
    msg.println(F("# Einrichtung abgeschlossen (mit 's' speichern)."));
    return;
  }
  if (strcmp(a1, "neu") == 0) {
    cfg.setupFlags &= (uint8_t)~(SETUP_DRIVE_CHECKED | SETUP_DONE);
    msg.println(F("# Einrichtung zurueckgesetzt: Assistent /einrichtung, Antrieb neu pruefen (mit 's' speichern)."));
    return;
  }
  msg.println(F("# Aufruf: einr | einr antrieb ok | einr fertig | einr neu"));
}

static void showInfo() {
  msg.println(F("# ---------------- Status ----------------"));
  msg.printf("# Firmware:       %s (übersetzt %s)\n", FW_VERSION, fwDate());
  // Stepping aus der ROM-Version (2 = A2, 3 = A3, 4 = A4); A2 hat das GPIO-Erratum E9 (siehe docs/hardware.md)
  msg.printf("# Prozessor:      RP2350 A%u (ARM), %lu MHz\n", (unsigned)rp2350_rom_version(),
              (unsigned long)(rp2040.f_cpu() / 1000000UL));
  msg.printf("# ADS1256:        %s\n", adsOk ? "bereit" : "NICHT initialisiert");
  if (adsOk) {
    msg.printf("# Datenrate:      %.1f SPS (Stufe %g, Quarz %.3f MHz), PGA %u, Bereich +-%.3f mV\n",
                ads.sampleRate(), ads.rateName(), ads.clockHz() / 1e6, ads.gain(), ads.fullScaleMicrovolts() / 1000.0);
    msg.printf("# Aufloesung:     1 Count = %.4f nV\n", ads.microvoltsPerCount() * 1000.0);
    msg.printf("# Betrieb:        %s, SPI %.2f MHz\n",
                ads.isContinuous() ? "Dauerbetrieb (RDATAC, Kern 1)" : "ANGEHALTEN", ads.spiClock() / 1e6);
    msg.printf("# Ringpuffer:     max. %lu von %lu belegt\n",
                (unsigned long)ads.ringMaximum(), (unsigned long)ADS1256::RING_SIZE);
    msg.printf("# Verlorene Werte: %lu (DRDY verpasst %lu, Puffer voll %lu, Interrupt blockiert %lu)\n",
                (unsigned long)ads.overruns(), (unsigned long)ads.lostDrdy(),
                (unsigned long)ads.lostFull(), (unsigned long)ads.lostGap());
  }
  if (cfg.filterMs == 0) {
    msg.println(F("# Glaettung:      aus"));
  } else {
    msg.printf("# Glaettung:      %.3f s (%u Bloecke zu je %lu Werten)\n",
                filterSeconds(), filterBlocks(), (unsigned long)filterBlockLength());
  }
  msg.printf("# Ausgabemodus:   %u\n", cfg.mode);
  msg.printf("# Freier Heap:    %lu Byte\n", (unsigned long)rp2040.getFreeHeap());
  msg.printf("# Tara:           %.1f Counts\n", cfg.tare);
  msg.printf("# Faktor:         %.5f Counts/g (%s)\n", cfg.factor,
              cfg.calibrated ? "kalibriert" : "Schaetzwert, NICHT kalibriert");
  wifiInfo();
  watchdogInfo();
  {
    const drive::Status s = drive::status();
    msg.printf("# Antrieb:        %s, %s\n", drive::stateText(s.state),
                mot.stepsPerMm > 0.0f ? "eingerichtet ('mot' fuer Details)" : "nicht eingerichtet ('mp spmm')");
  }
  msg.printf("# Einrichtung:    %s\n", (cfg.setupFlags & SETUP_DONE) ? "abgeschlossen" : "NICHT abgeschlossen ('einr')");
  msg.println(F("# -----------------------------------------"));
}

static void registerDump() {
  static const char *const NAMES[ADS1256::REG_COUNT] = {
    "STATUS", "MUX", "ADCON", "DRATE", "IO", "OFC0", "OFC1", "OFC2", "FSC0", "FSC1", "FSC2"
  };
  uint8_t r[ADS1256::REG_COUNT];
  bool continuousOk = false;
  if (!adcReadRegisters(r, continuousOk)) return;  // Kern 1 hält RDATAC kurz an
  if (!continuousOk) msg.println(F("# FEHLER: Dauerbetrieb nach dem Lesen nicht wieder gestartet ('init')."));

  msg.println(F("# ---------------- Register ADS1256 ----------------"));
  for (uint8_t i = 0; i < ADS1256::REG_COUNT; i++) {
    msg.printf("#  0x%02X %-6s = 0x%02X\n", i, NAMES[i], r[i]);
  }
  msg.printf("# STATUS: ID=%u, ORDER=%s, ACAL=%u, BUFEN=%u\n", r[0] >> 4,
              (r[0] & ADS1256::STATUS_ORDER) ? "LSB" : "MSB",
              (r[0] & ADS1256::STATUS_ACAL) ? 1 : 0, (r[0] & ADS1256::STATUS_BUFEN) ? 1 : 0);
  msg.printf("# MUX:    AINP=%u, AINN=%u (8 = AINCOM)\n", r[1] >> 4, r[1] & 0x0F);
  msg.printf("# ADCON:  CLKOUT=%u, SDCS=%u, PGA=%u\n", (r[2] >> 5) & 0x03, (r[2] >> 3) & 0x03, 1u << (r[2] & 0x07));
  msg.printf("# DRATE:  Stufe %g = %.1f SPS\n", ADS1256::rateFromCode(r[3]),
              ADS1256::rateFromCode(r[3]) * ads.clockFactor());
  uint32_t ofc = ((uint32_t)r[7] << 16) | ((uint32_t)r[6] << 8) | r[5];
  uint32_t fsc = ((uint32_t)r[10] << 16) | ((uint32_t)r[9] << 8) | r[8];
  msg.printf("# OFC:    %ld (Offsetkalibrierung)\n", (long)ADS1256::signExtend24(ofc));
  msg.printf("# FSC:    %lu (Verstaerkungskalibrierung)\n", (unsigned long)fsc);
  msg.println(F("# ---------------------------------------------------"));
}

static void showRates() {
  msg.print(F("# Gueltige Datenraten (Stufen, SPS bei 7,68 MHz):"));
  for (uint8_t i = 0; i < ADS1256::rateCount(); i++) msg.printf(" %g", ADS1256::rateByIndex(i));
  msg.println();
  if (fabsf(ads.clockFactor() - 1.0f) > 1e-4f) {
    msg.printf("# Quarz %.3f MHz: tatsaechliche Rate = Stufe x %.4f (z. B. 2000 -> %.1f SPS)\n",
                ads.clockHz() / 1e6, ads.clockFactor(), 2000.0f * ads.clockFactor());
  }
}

void processCommand(char *text) {
  // 'wlan ...' vor der Umwandlung in Kleinbuchstaben: SSID und Passwort unterscheiden sie
  while (*text == ' ' || *text == '\t') text++;
  if (strncasecmp(text, "wlan", 4) == 0 && (text[4] == ' ' || text[4] == '\t' || text[4] == '\0')) {
    wifiCommand(text + 4);
    return;
  }
  // Kleinbuchstaben; deutsches Dezimalkomma in Punkt umwandeln
  for (char *p = text; *p; p++) {
    if (*p == ',') *p = '.';
    else *p = (char)tolower((unsigned char)*p);
  }
  const uint8_t ARG_MAX = 18;
  char *arg[ARG_MAX];
  uint8_t argc = 0;
  char *cmd = strtok(text, " \t=");
  if (!cmd) return;
  while (argc < ARG_MAX && (arg[argc] = strtok(nullptr, " \t=")) != nullptr) argc++;
  char *a1 = argc > 0 ? arg[0] : nullptr;
  char *a2 = argc > 1 ? arg[1] : nullptr;

  // ----- immer erlaubt -----
  if (is(cmd, "h", "hilfe") || strcmp(cmd, "?") == 0) { showHelp(); return; }
  if (is(cmd, "i", "info")) { showInfo(); return; }
  if (strcmp(cmd, "cfg") == 0) { sendCfg(); return; }
  if (is(cmd, "x", "stop")) {
    if (drive::busy()) {           // Motor hat Vorrang
      drive::stop();
      msg.println(F("# Antrieb: STOPP."));
      return;
    }
    if (jobRunning()) abortJob("durch Benutzer");
    else setMode(MODE_OFF);
    return;
  }
  if (strcmp(cmd, "mot") == 0) { motorCommand(a1, a2); return; }
  if (strcmp(cmd, "mp") == 0)  { motorParameter(a1, a2); return; }
  if (strcmp(cmd, "einr") == 0) { setupCommand(a1, a2); return; }
  if (strcmp(cmd, "enc") == 0) { encoderCommand(a1); return; }
  if (is(cmd, "m", "modus")) {    // auch während eines Auftrags erlaubt
    long m = -1;
    if (a1) {
      if (strcmp(a1, "aus") == 0) m = MODE_OFF;
      else if (strcmp(a1, "lesbar") == 0) m = MODE_READABLE;
      else if (strcmp(a1, "csv") == 0) m = MODE_CSV;
      else if (strncmp(a1, "plot", 4) == 0) m = MODE_PLOTTER;
      else if (strncmp(a1, "bin", 3) == 0) m = MODE_BINARY;
      else if (isdigit((unsigned char)a1[0])) m = strtol(a1, nullptr, 10);
    }
    if (m < MODE_OFF || m > MODE_BINARY) {
      msg.println(F("# Aufruf: m <0..4>  (0 aus, 1 lesbar, 2 CSV, 3 Plotter, 4 binaer)"));
      return;
    }
    setMode((uint8_t)m);
    return;
  }
  if (strcmp(cmd, "sim") == 0) {
    if (a1 && strcmp(a1, "an") == 0)       motorSetSimulation(true);
    else if (a1 && strcmp(a1, "aus") == 0) motorSetSimulation(false);
    else motorSimParameter(a1 ? a1 : "par", a2);
    return;
  }
  if (strcmp(cmd, "pr") == 0) {
    if (a1 && strcmp(a1, "x") == 0) { drive::stop(); msg.println(F("# Antrieb: STOPP.")); return; }
    pressStart("Befehl");
    return;
  }
  if (strcmp(cmd, "sit") == 0) {
    if (!a1) { batchesInfo(); return; }
    // Name/Notiz dürfen Leerzeichen enthalten: alles ab dem zweiten Wort wieder zusammensetzen
    char text[64] = "";
    for (uint8_t i = 1; i < argc; i++) {
      if (i > 1) strlcat(text, " ", sizeof(text));
      strlcat(text, arg[i], sizeof(text));
    }
    if (strcmp(a1, "neu") == 0)  { batchNew(text[0] ? text : "Sitzung", ""); return; }
    if (strcmp(a1, "zu") == 0)   { batchClose(); return; }
    if (strcmp(a1, "wahl") == 0 && a2) { batchSelect((uint16_t)strtoul(a2, nullptr, 10)); return; }
    if (strcmp(a1, "loeschen") == 0 && a2) {
      if (argc < 3 || strcmp(arg[2], "ja") != 0) { msg.printf("# Zur Bestaetigung: sit loeschen %s ja\n", a2); return; }
      batchDelete((uint16_t)strtoul(a2, nullptr, 10));
      return;
    }
    if (strcmp(a1, "pl") == 0 && a2) {                  // Pressung der aktiven Sitzung löschen
      if (!batchActive()) { msg.println(F("# Keine aktive Sitzung.")); return; }
      if (argc < 3 || strcmp(arg[2], "ja") != 0) { msg.printf("# Zur Bestaetigung: sit pl %s ja\n", a2); return; }
      if (pressRunning() || drive::busy()) { msg.println(F("# Antrieb faehrt - erst im Stillstand loeschen.")); return; }
      batchDeletePress(batchActive(), strtoul(a2, nullptr, 10));
      return;
    }
    msg.println(F("# Aufruf: sit | sit neu <Name> | sit wahl <Nr> | sit zu | sit loeschen <Nr> ja | sit pl <Pressung> ja"));
    return;
  }
  if (strcmp(cmd, "wd") == 0) {
    if (!a1) { watchdogInfo(); return; }
    const bool k0 = a2 && strcmp(a2, "0") == 0, k1 = a2 && strcmp(a2, "1") == 0;
    if (strcmp(a1, "test") != 0 || !(k0 || k1)) { msg.println(F("# Aufruf: wd  bzw.  wd test 0|1")); return; }
    if (drive::busy()) { msg.println(F("# Antrieb faehrt - Test erst danach ('x').")); return; }
    flushOutput();
    watchdogTest(k1 ? 1 : 0);
    return;
  }
  if (strcmp(cmd, "ws") == 0) {
    float s = a1 ? strtof(a1, nullptr) : 0.0f;
    if (!a1 || !isfinite(s) || s < 0.5f || s > 60.0f) { msg.println(F("# Aufruf: ws <0.5..60>  (Sekunden)")); return; }
    webStatSec = s;
    webStatReset();
    msg.printf("# Live-Statistik im Web ueber %.1f s.\n", webStatSec);
    return;
  }
  if (is(cmd, "fl", "filter")) {  // Glättung, auch während eines Auftrags (Aufträge nutzen Rohwerte)
    float s = -1.0f;
    if (a1 && strcmp(a1, "aus") == 0) s = 0.0f;
    else if (a1) s = strtof(a1, nullptr);
    if (!isfinite(s) || s < 0.0f || s > FILTER_MAX_MS / 1000.0f) {
      msg.printf("# Aufruf: fl <Sekunden 0..%u>   z. B. 'fl 0.5', 'fl 0' bzw. 'fl aus' = keine Glaettung\n",
                  FILTER_MAX_MS / 1000u);
      return;
    }
    cfg.filterMs = (uint16_t)lroundf(s * 1000.0f);
    filterReset();
    if (cfg.filterMs == 0) {
      msg.println(F("# Glaettung aus (jeder Rohwert wird direkt angezeigt). Mit 's' speichern."));
    } else {
      msg.printf("# Glaettung: gleitender Mittelwert ueber %.3f s = %lu Werte bei %.1f SPS. Mit 's' speichern.\n",
                  filterSeconds(), (unsigned long)filterBlocks() * filterBlockLength(), ads.sampleRate());
    }
    sendCfg();
    return;
  }
  // Alle folgenden Befehle halten den ADC an, schreiben Flash oder ändern Tara/Faktor:
  // nicht während einer Fahrt (Kraftüberwachung!)
  if (drive::busy()) {
    msg.println(F("# Antrieb faehrt - Befehl erst danach moeglich (Stopp mit 'x')."));
    return;
  }
  if (jobRunning()) {
    msg.println(F("# Es laeuft noch ein Auftrag - Abbruch mit 'x'."));
    return;
  }
  if (strcmp(cmd, "init") == 0) { initADS(); return; }

  // ----- Befehle ohne ADC -----
  if (is(cmd, "f", "faktor")) {
    float f = a1 ? strtof(a1, nullptr) : 0.0f;
    if (!a1 || !isfinite(f) || f == 0.0f) { msg.println(F("# Aufruf: f <Counts pro Gramm>, ungleich 0")); return; }
    cfg.factor = f;
    cfg.calibrated = 1;
    driveSend(drive::CommandType::PARAM, 0);
    msg.printf("# Kalibrierfaktor gesetzt: %.5f Counts/g (mit 's' speichern)\n", cfg.factor);
    sendCfg();
    return;
  }
  if (is(cmd, "s", "speichern")) {
    flushOutput();
    msg.println(saveSettings() ? F("# Einstellungen im Flash gespeichert.")
                                          : F("# FEHLER: Speichern im Flash fehlgeschlagen!"));
    return;
  }
  if (is(cmd, "w", "werk")) {
    if (!a1 || strcmp(a1, "ja") != 0) {
      msg.println(F("# Loescht Tara und Kalibrierung! Zur Bestaetigung 'w ja' eingeben."));
      return;
    }
    uint8_t mode = cfg.mode;     // Ausgabemodus beibehalten
    defaultSettings();
    driveSend(drive::CommandType::PARAM, 0);
    filterReset();
    if (adsOk) setRate(cfg.drateCode, false);
    flushOutput();
    msg.println(saveSettings() ? F("# Werkseinstellungen geladen und gespeichert.")
                                          : F("# Werkseinstellungen geladen, Speichern FEHLGESCHLAGEN."));
    cfg.mode = mode;
    sendCfg();
    return;
  }

  // ----- Befehle, die den ADC brauchen -----
  if (!adsOk) {
    msg.println(F("# ADS1256 nicht initialisiert - Befehl nicht moeglich ('init' versuchen) oder unbekannt ('h')."));
    return;
  }

  if (is(cmd, "t", "tara")) {
    uint32_t n = a1 ? strtoul(a1, nullptr, 10) : defaultN(2.0f, 20);
    startJob(JOB_TARE, n);
    return;
  }
  if (is(cmd, "k", "kal")) {
    float g = a1 ? strtof(a1, nullptr) : 0.0f;
    if (!a1 || !isfinite(g) || g <= 0.0f) { msg.println(F("# Aufruf: k <Gewicht in Gramm> [n]   z. B. 'k 5000'")); return; }
    if (g > ALARM_LIMIT_G) { msg.println(F("# Gewicht liegt ueber 120 % Nennlast - abgelehnt.")); return; }
    uint32_t n = a2 ? strtoul(a2, nullptr, 10) : defaultN(2.0f, 20);
    startCalibration(g, n);
    return;
  }
  if (is(cmd, "n", "rausch")) {
    uint32_t n = a1 ? strtoul(a1, nullptr, 10) : defaultN(5.0f, 100);
    startJob(JOB_NOISE, n);
    return;
  }
  if (is(cmd, "nv", "rauschvergleich")) {
    float sek = a1 ? strtof(a1, nullptr) : 3.0f;
    if (!isfinite(sek) || sek < 0.5f || sek > 600.0f) {
      msg.println(F("# Aufruf: nv [Sekunden 0.5..600] [sps sps ...]   z. B. 'nv 5 500 1000 2000'"));
      return;
    }
    float rates[COMPARE_MAX];
    uint8_t count = 0;
    for (uint8_t i = 1; i < argc && count < COMPARE_MAX; i++) {
      uint8_t code;
      float sps = strtof(arg[i], nullptr);
      if (!ads.codeForRate(sps, code)) {
        msg.printf("# Ungueltige Datenrate '%s'.\n", arg[i]);
        showRates();
        return;
      }
      rates[count++] = ADS1256::rateFromCode(code);   // als Stufe
    }
    if (count == 0) {
      for (float r : COMPARE_DEFAULT) rates[count++] = r;
    }
    startCompare(sek, rates, count);
    return;
  }
  if (is(cmd, "r", "rate")) {
    uint8_t code = 0;
    float sps = a1 ? strtof(a1, nullptr) : 0.0f;
    if (!a1 || !ads.codeForRate(sps, code)) { showRates(); return; }
    // blockiert für die Dauer der Selbstkalibrierung (bei 10 SPS ca. 0,3 s)
    if (setRate(code, true) && ADS1256::rateFromCode(code) > 2000.0f && cfg.mode != MODE_BINARY && cfg.mode != MODE_OFF) {
      msg.println(F("# Hinweis: Ueber 2000 SPS fuer Datenaufzeichnung ueber USB den Binaermodus ('m 4') verwenden."));
    }
    return;
  }
  if (is(cmd, "d", "reg")) { registerDump(); return; }
  if (is(cmd, "c", "selfcal")) {
    bool ok = adcSelfCalibration();                     // Kern 1 hält RDATAC kurz an
    filterReset();
    msg.println(ok ? F("# Selbstkalibrierung des ADC abgeschlossen.") : F("# FEHLER: DRDY-Timeout bei der Selbstkalibrierung."));
    return;
  }

  msg.printf("# Unbekannter Befehl '%s' - 'h' zeigt die Hilfe.\n", cmd);
}

// ===========================================================================
// Zeichen einsammeln, bei Zeilenende Befehl ausführen (nicht blockierend)
// ===========================================================================
void readSerial() {
  while (Serial.available() > 0) {
    char c = (char)Serial.read();
    if (c == '\r' || c == '\n') {
      if (lineLen > 0) {
        line[lineLen] = '\0';
        lineLen = 0;
        processCommand(line);
      }
    } else if (lineLen < sizeof(line) - 1) {
      line[lineLen++] = c;
    }
  }
}
