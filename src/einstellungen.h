/*
 * einstellungen.h - Im Flash gespeicherte Einstellungen
 *
 * Speicherort: Datei /einst.bin im LittleFS (128 Byte = die drei Blöcke hintereinander).
 * Gespeichert wird stromausfallsicher: /einst.neu schreiben, zurücklesen, auf /einst.bin
 * umbenennen (LittleFS ersetzt atomar). Ohne Dateisystem und als Rückfallebene beim Laden
 * (ältere Firmware) dient die EEPROM-Emulation (256 Byte):
 *   Adresse  0: Einstellungen (32 Byte, Magic "WLZ1")
 *   Adresse 64: MotorSettings    (64 Byte, Magic "MOT1")
 *   Adresse 128: PressSettings  (32 Byte, Magic "PRS1")
 * Jeder Block wird einzeln geprüft: erst aus der Datei, sonst aus dem EEPROM, sonst Standard.
 *
 * Layout ändern: Größe über die reservierten Bytes halten (static_assert) oder die
 * Version erhöhen. Passt Magic, Version oder CRC nicht, gelten die Standardwerte.
 *
 * WLAN-Zugangsdaten liegen getrennt davon in /wlan.bin (128 Byte, Magic "WLN1", nur LittleFS,
 * gleiches Speicherverfahren über /wlan.neu). Sie werden sofort gespeichert, nicht erst mit 's'.
 */
#pragma once

#include <Arduino.h>

constexpr uint16_t FILTER_MAX_MS      = 60000;   // längste Glättung: 60 s
constexpr uint16_t FILTER_DEFAULT_MS = 200;     // Standard: 0,2 s

// Im Flash gespeicherte Einstellungen (32 Byte, ohne Füllbytes)
struct Settings {
  uint32_t magic;
  uint32_t version;
  double   tare;          // Nullpunkt in Counts
  float    factor;        // Counts pro Gramm (vorzeichenbehaftet)
  uint16_t filterMs;      // Glättung: gleitender Mittelwert über filterMs Millisekunden (0 = aus)
  uint8_t  calibrated;    // 1 = Faktor stammt aus Kalibrierung/Eingabe
  uint8_t  drateCode;     // DRATE-Register
  uint8_t  mode;         // Ausgabemodus
  uint8_t  setupFlags;   // Erstinbetriebnahme: Bits EINR_* (0 in älteren Blöcken = nichts erledigt)
  uint16_t compliance1000;     // Nachgiebigkeit von Rahmen + Matrize in 0,001 µm/N für den Ausgleich beim Setzen
                          // ('mp nachg', 0 = aus; 0 in älteren Blöcken)
  uint32_t crc;
};
static_assert(sizeof(Settings) == 32, "Einstellungen muessen 32 Byte gross sein");

// Bits in Einstellungen::einrichtung (Befehl 'einr', Einrichtungs-Assistent /einrichtung)
constexpr uint8_t SETUP_DRIVE_CHECKED = 0x01;   // Richtung und Weg je mm am Antrieb bestätigt ('einr antrieb ok');
                                                  // ohne: kein 'mot kal', kein Pressen (außer Simulation).
                                                  // 'mp spmm/dir/inv' mit neuem Wert löscht das Bit.
constexpr uint8_t SETUP_DONE           = 0x02;   // Einrichtungs-Assistent abgeschlossen ('einr fertig')

// Antrieb-Einstellungen im Flash (eigener Block ab Adresse 64, 64 Byte)
struct MotorSettings {
  uint32_t magic;
  uint32_t version;
  float    stepsPerMm;   // 0 = nicht eingerichtet -> keine Bewegung
  float    vSearchMmS;        // Kontaktsuche und Überlauf
  float    vJogMmS;       // Tippbetrieb und Rückfahrt
  float    accMmS2;
  float    strokeMm;           // maximaler Suchweg
  float    contactG;        // Laständerung, die als Kontakt gilt
  float    maxForceG;       // Abwärtsfahrt stoppt sofort ab dieser Kraft (max. Nennlast)
  int32_t  overSteps;   // Überlauf nach dem Kontakt
  uint8_t  dirDown;           // DIR-Pegel für "ab"
  uint8_t  inverted;      // PUL/DIR/ENA invertiert
  uint8_t  enaMode;        // 0 aus, 1 Opto an = Motor aus, 2 Opto an = Motor ein
  uint8_t  almMode;        // 0 aus, 1 Alarm bei LOW, 2 Alarm bei HIGH
  uint8_t  calValid;      // Ergebnis der letzten Endpunkt-Kalibrierung vorhanden
  uint8_t  calReason;        // 1 = Überlauf erreicht, 2 = Maximalkraft erreicht
  uint16_t calReturn100;     // Rückstellweg nach dem Kalibrieren in 0,01 mm über dem Werkzeug-Endpunkt (0 = Startposition)
  int32_t  calDepth;        // Schritte vom Start bis zum Kontakt
  int32_t  calEnd;         // Schritte vom Kontakt bis zum Endpunkt
  float    calForceG;       // Kraft am Endpunkt
  uint32_t crc;
};
static_assert(sizeof(MotorSettings) == 64, "MotorEinst muss 64 Byte gross sein");

// Pressvorgang (eigener Block ab Adresse 128, 32 Byte)
struct PressSettings {
  uint32_t magic;
  uint32_t version;
  float    approachMm;       // Eilgang bis so viele mm über dem Werkzeug-Endpunkt, danach Pressgeschwindigkeit
  float    vPressMmS;       // Pressgeschwindigkeit
  uint32_t holdMs;          // Haltezeit am Endpunkt
  float    vApproachMmS;     // Anfahrt bis zum Anfahrpunkt (0 in älteren Blöcken = PRESS_V_DEFAULT_MMS)
  float    vReturnMmS;       // Rückfahrt nach dem Pressen (0 in älteren Blöcken = PRESS_V_DEFAULT_MMS)
  uint32_t crc;
};
static_assert(sizeof(PressSettings) == 32, "PresseEinst muss 32 Byte gross sein");

// WLAN-Zugangsdaten (/wlan.bin, 128 Byte). Leere SSID = keine Zugangsdaten -> Einrichtungs-Hotspot.
constexpr size_t WIFI_SSID_MAX     = 32;   // ohne Nullbyte
constexpr size_t WIFI_PASSWORD_MAX = 63;   // WPA2: 8..63 Zeichen, leer = offenes Netz
constexpr size_t WIFI_NAME_MAX     = 22;   // Gerätename (mDNS): a-z, 0-9, '-'
struct WifiCredentials {
  uint32_t magic;
  char     ssid[WIFI_SSID_MAX + 1];
  char     password[WIFI_PASSWORD_MAX + 1];
  char     name[WIFI_NAME_MAX + 1];
  uint32_t crc;                     // 4 + 33 + 64 + 23 + 4 = 128 Byte, keine Füllbytes
};
static_assert(sizeof(WifiCredentials) == 128, "WlanZugang muss 128 Byte gross sein");

extern Settings cfg;
extern MotorSettings    mot;
extern PressSettings   pres;

void defaultSettings();
void motorDefaults();
void pressDefaults();
void settingsStart();        // nach batchesStart(): Blöcke laden bzw. Standardwerte, melden
bool saveSettings();      // alle Blöcke mit CRC schreiben
bool loadWifiCredentials(WifiCredentials &z);              // false: keine gültige /wlan.bin (z unverändert)
bool saveWifiCredentials(WifiCredentials &z);          // setzt magic/crc; false im Antriebslauf oder ohne Dateisystem
bool deleteWifiCredentials();                        // /wlan.bin entfernen (false im Antriebslauf)
