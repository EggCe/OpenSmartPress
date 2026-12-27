#include "einstellungen.h"

#include <EEPROM.h>
#include <LittleFS.h>
#include <math.h>
#include "konfig.h"
#include "meldung.h"
#include "pruefsumme.h"
#include "sitzungen.h"
#include "usb_ausgabe.h"
#include "verarbeitung.h"
#include "watchdog.h"
#include "treiber/ADS1256.h"
#include "treiber/Antrieb.h"

static constexpr uint32_t SETTINGS_MAGIC      = 0x315A4C57UL;   // "WLZ1"
static constexpr uint32_t SETTINGS_VERSION    = 1;
static constexpr int      SETTINGS_EEPROM_ADDR = 0;
static constexpr uint32_t MOTOR_MAGIC      = 0x31544F4DUL;   // "MOT1"
static constexpr uint32_t MOTOR_VERSION    = 1;
static constexpr int      MOTOR_EEPROM_ADDR = 64;
static constexpr uint32_t PRESS_SETTINGS_MAGIC     = 0x31535250UL;   // "PRS1"
static constexpr uint32_t PRESS_SETTINGS_VERSION   = 1;
static constexpr int      PRESS_EEPROM_ADDR = 128;
static constexpr size_t   EEPROM_SIZE   = 256;

// Datei im LittleFS: die drei Blöcke hintereinander (wie im EEPROM, ohne Lücken)
static const char *const SETTINGS_FILE     = "/einst.bin";
static const char *const SETTINGS_FILE_NEW = "/einst.neu";   // wird geschrieben und dann umbenannt
struct SettingsFile {
  Settings e;
  MotorSettings    m;
  PressSettings   p;
};
static_assert(sizeof(SettingsFile) == 128, "EinstDatei muss 128 Byte gross sein");

Settings cfg;
MotorSettings    mot;
PressSettings   pres;

// ===========================================================================
// Standardwerte und Prüfung
// ===========================================================================
void defaultSettings() {
  memset(&cfg, 0, sizeof(cfg));
  cfg.magic        = SETTINGS_MAGIC;
  cfg.version      = SETTINGS_VERSION;
  cfg.tare         = 0.0;
  cfg.factor       = DEFAULT_FACTOR;
  cfg.filterMs     = FILTER_DEFAULT_MS;
  cfg.calibrated   = 0;
  cfg.drateCode    = ADS1256::DR_100;
  cfg.mode        = MODE_READABLE;
}

static bool valid(const Settings &e) {
  return e.magic == SETTINGS_MAGIC && e.version == SETTINGS_VERSION &&
         e.crc == crc32((const uint8_t *)&e, sizeof(e) - sizeof(e.crc)) &&
         isfinite(e.tare) && isfinite(e.factor) && e.factor != 0.0f &&
         e.filterMs <= FILTER_MAX_MS &&
         ADS1256::rateFromCode(e.drateCode) > 0.0f && e.mode <= MODE_BINARY;
}

void motorDefaults() {
  memset(&mot, 0, sizeof(mot));
  mot.magic         = MOTOR_MAGIC;
  mot.version       = MOTOR_VERSION;
  mot.stepsPerMm = 0.0f;          // muss eingestellt werden ('mp spmm')
  mot.vSearchMmS      = 1.0f;
  mot.vJogMmS     = 5.0f;
  mot.accMmS2       = 20.0f;
  mot.strokeMm         = 45.0f;
  mot.contactG      = 100.0f;
  mot.maxForceG     = 50000.0f;
  mot.overSteps = 10;
  mot.dirDown         = 1;
  mot.inverted    = 0;
  mot.enaMode      = 0;
  mot.almMode      = 0;
}

static bool valid(const MotorSettings &e) {
  return e.magic == MOTOR_MAGIC && e.version == MOTOR_VERSION &&
         e.crc == crc32((const uint8_t *)&e, sizeof(e) - sizeof(e.crc)) &&
         isfinite(e.stepsPerMm) && e.stepsPerMm >= 0.0f &&
         isfinite(e.vSearchMmS) && isfinite(e.vJogMmS) && isfinite(e.accMmS2) &&
         e.strokeMm > 0.0f && e.strokeMm <= 45.0f && e.maxForceG > 0.0f && e.maxForceG <= RATED_LOAD_G &&
         e.dirDown <= 1 && e.inverted <= 1 && e.enaMode <= 2 && e.almMode <= 2 &&
         e.calReturn100 <= (uint16_t)lroundf(CAL_RETURN_MAX_MM * 100.0f);
}

void pressDefaults() {
  memset(&pres, 0, sizeof(pres));
  pres.magic     = PRESS_SETTINGS_MAGIC;
  pres.version   = PRESS_SETTINGS_VERSION;
  pres.approachMm = PRESS_PATH_DEFAULT_MM;   // 5 mm pressen, darüber Eilgang (einstellbar bis PRESS_PATH_MAX_MM)
  pres.vPressMmS = 1.0f;
  pres.holdMs    = 0;
  pres.vApproachMmS = PRESS_V_DEFAULT_MMS;
  pres.vReturnMmS   = PRESS_V_DEFAULT_MMS;
}

// 0 = Block aus älterer Firmware (Reservebytes), sonst im erlaubten Bereich
static bool speedValid(float v) {
  return v == 0.0f || (isfinite(v) && v >= PRESS_V_MIN_MMS && v <= PRESS_V_MAX_MMS);
}

static bool valid(const PressSettings &e) {
  return e.magic == PRESS_SETTINGS_MAGIC && e.version == PRESS_SETTINGS_VERSION &&
         e.crc == crc32((const uint8_t *)&e, sizeof(e) - sizeof(e.crc)) &&
         isfinite(e.approachMm) && e.approachMm >= 0.0f && e.approachMm <= 45.0f &&
         isfinite(e.vPressMmS) && e.vPressMmS >= 0.01f && e.vPressMmS <= 20.0f &&
         e.holdMs <= 60000 && speedValid(e.vApproachMmS) && speedValid(e.vReturnMmS);
}

// ===========================================================================
// Laden
// ===========================================================================
static bool readFile(const char *path, SettingsFile &d) {
  File f = LittleFS.open(path, "r");
  if (!f) return false;
  const bool ok = f.read((uint8_t *)&d, sizeof(d)) == sizeof(d);
  f.close();
  return ok;
}

// Block aus der Datei (falls gültig), sonst aus dem alten EEPROM-Bereich, sonst false
template <typename T>
static bool loadBlock(T &target, bool filePresent, const T &fromFile, int eepromAddr, bool &fromEeprom) {
  if (filePresent && valid(fromFile)) { target = fromFile; return true; }
  T e;
  EEPROM.get(eepromAddr, e);
  if (!valid(e)) return false;
  target = e;
  fromEeprom = true;
  return true;
}

void settingsStart() {
  // Ältere Firmware speicherte im EEPROM-Sektor; er bleibt als Rückfallebene lesbar.
  EEPROM.begin(EEPROM_SIZE);
  SettingsFile d;
  memset(&d, 0, sizeof(d));
  // Normalfall /einst.bin. /einst.neu nur, falls der Strom beim allerersten Speichern
  // zwischen Schreiben und Umbenennen ausfiel (unvollständig -> CRC passt nicht).
  const bool filePresent = filesystemOk() && (readFile(SETTINGS_FILE, d) || readFile(SETTINGS_FILE_NEW, d));
  bool fromEeprom = false;

  if (loadBlock(cfg, filePresent, d.e, SETTINGS_EEPROM_ADDR, fromEeprom)) {
    msg.printf("# Einstellungen geladen: Tara %.1f Counts, Faktor %.5f Counts/g%s\n",
                cfg.tare, cfg.factor, cfg.calibrated ? "" : " (unkalibriert)");
  } else {
    defaultSettings();
    msg.println(F("# Keine gueltigen Einstellungen im Flash - Standardwerte aktiv (unkalibriert)."));
  }
  // Binärmodus nicht automatisch starten (unlesbar im seriellen Monitor);
  // er wird nur mit 'm 4' eingeschaltet.
  if (cfg.mode == MODE_BINARY) cfg.mode = MODE_READABLE;

  if (loadBlock(mot, filePresent, d.m, MOTOR_EEPROM_ADDR, fromEeprom)) {
    msg.printf("# Antrieb-Einstellungen geladen: %.3f Schritte/mm%s\n", mot.stepsPerMm,
                mot.stepsPerMm > 0.0f ? "" : " (nicht eingerichtet: 'mp spmm <wert>')");
  } else {
    motorDefaults();
    msg.println(F("# Antrieb: Standardwerte, nicht eingerichtet ('mp' zeigt die Parameter)."));
    cfg.setupFlags &= (uint8_t)~(SETUP_DRIVE_CHECKED | SETUP_DONE);   // Prüfung galt den alten Werten
  }
  if (!(cfg.setupFlags & SETUP_DONE)) {
    msg.println(F("# Einrichtung nicht abgeschlossen: Assistent unter http://<name>.local/einrichtung ('einr')."));
  }

  if (loadBlock(pres, filePresent, d.p, PRESS_EEPROM_ADDR, fromEeprom)) {
    if (pres.approachMm > PRESS_PATH_MAX_MM) pres.approachMm = PRESS_PATH_MAX_MM;   // Werte außerhalb des erlaubten Bereichs begrenzen
    if (pres.vApproachMmS == 0.0f) pres.vApproachMmS = PRESS_V_DEFAULT_MMS;  // ältere Blöcke: Reservebytes
    if (pres.vReturnMmS == 0.0f)   pres.vReturnMmS   = PRESS_V_DEFAULT_MMS;
  } else {
    pressDefaults();
    msg.println(F("# Pressvorgang: Standardwerte (Pressen ab 5 mm, 1 mm/s, An-/Rueckfahrt 3 mm/s, keine Haltezeit)."));
  }

  if (fromEeprom && filesystemOk()) {
    msg.println(F("# Einstellungen stammen aus dem alten EEPROM-Bereich - mit 's' stromausfallsicher in /einst.bin speichern."));
  }
}

// ===========================================================================
// Speichern
// ===========================================================================
// Mit Dateisystem: /einst.neu vollständig schreiben, zurücklesen und dann auf /einst.bin
// umbenennen. LittleFS ersetzt das Ziel dabei in einem Schritt - ein Stromausfall hinterlässt
// immer die alte oder die neue, aber nie eine halbe Fassung. (Der EEPROM-Sektor dagegen wird
// gelöscht und neu beschrieben; fällt dazwischen der Strom aus, sind alle Blöcke weg.)
static bool writeFile() {
  const SettingsFile d = {cfg, mot, pres};
  File f = LittleFS.open(SETTINGS_FILE_NEW, "w");
  if (!f) return false;
  const bool written = f.write((const uint8_t *)&d, sizeof(d)) == sizeof(d);
  f.close();
  SettingsFile sample;
  if (!written || !readFile(SETTINGS_FILE_NEW, sample) || memcmp(&sample, &d, sizeof(d)) != 0) return false;
  return LittleFS.rename(SETTINGS_FILE_NEW, SETTINGS_FILE);
}

bool saveSettings() {
  // Flash schreiben hält Kern 1 an (ADC-Interrupt, Schrittzählung): nie während einer Fahrt
  if (drive::busy()) return false;
  cfg.crc  = crc32((const uint8_t *)&cfg, sizeof(cfg) - sizeof(cfg.crc));
  mot.crc  = crc32((const uint8_t *)&mot, sizeof(mot) - sizeof(mot.crc));
  pres.crc = crc32((const uint8_t *)&pres, sizeof(pres) - sizeof(pres.crc));
  // Flash-Schreiben sperrt die Interrupts und hält Kern 1 kurz an. Die dabei
  // verpassten Wandlungen erkennt der Treiber am Zeitstempel (Lücke in seq).
  bool ok;
  if (filesystemOk()) {
    ok = writeFile();
  } else {                         // ohne Dateisystem (falsche Flash-Aufteilung): EEPROM-Sektor
    EEPROM.put(SETTINGS_EEPROM_ADDR, cfg);
    EEPROM.put(MOTOR_EEPROM_ADDR, mot);
    EEPROM.put(PRESS_EEPROM_ADDR, pres);
    ok = EEPROM.commit();
  }
  watchdogHold();                // Kern 1 war während des Schreibens angehalten
  sampleTimeoutRestart();
  return ok;
}

// ===========================================================================
// WLAN-Zugangsdaten (/wlan.bin)
// ===========================================================================
static constexpr uint32_t WIFI_MAGIC = 0x314E4C57UL;   // "WLN1"
static const char *const WIFI_FILE     = "/wlan.bin";
static const char *const WIFI_FILE_NEW = "/wlan.neu";

static bool readWifiFile(const char *path, WifiCredentials &z) {
  File f = LittleFS.open(path, "r");
  if (!f) return false;
  WifiCredentials t;
  const bool readOk = f.read((uint8_t *)&t, sizeof(t)) == sizeof(t);
  f.close();
  if (!readOk || t.magic != WIFI_MAGIC || t.crc != crc32((const uint8_t *)&t, sizeof(t) - sizeof(t.crc))) return false;
  t.ssid[WIFI_SSID_MAX] = '\0';                         // Zeichenketten sicher abschließen
  t.password[WIFI_PASSWORD_MAX] = '\0';
  t.name[WIFI_NAME_MAX] = '\0';
  z = t;
  return true;
}

bool loadWifiCredentials(WifiCredentials &z) {
  return filesystemOk() && (readWifiFile(WIFI_FILE, z) || readWifiFile(WIFI_FILE_NEW, z));
}

bool saveWifiCredentials(WifiCredentials &z) {
  if (drive::busy() || !filesystemOk()) return false;   // Flash schreiben hält Kern 1 an
  z.magic = WIFI_MAGIC;
  z.crc = crc32((const uint8_t *)&z, sizeof(z) - sizeof(z.crc));
  bool ok = false;
  File f = LittleFS.open(WIFI_FILE_NEW, "w");
  if (f) {
    const bool written = f.write((const uint8_t *)&z, sizeof(z)) == sizeof(z);
    f.close();
    WifiCredentials sample;
    ok = written && readWifiFile(WIFI_FILE_NEW, sample) && memcmp(&sample, &z, sizeof(z)) == 0 &&
         LittleFS.rename(WIFI_FILE_NEW, WIFI_FILE);
  }
  watchdogHold();                // Kern 1 war während des Schreibens angehalten
  sampleTimeoutRestart();
  return ok;
}

bool deleteWifiCredentials() {
  if (drive::busy()) return false;
  if (filesystemOk()) {
    LittleFS.remove(WIFI_FILE_NEW);
    LittleFS.remove(WIFI_FILE);
  }
  watchdogHold();
  sampleTimeoutRestart();
  return true;
}
