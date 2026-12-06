/*
 * einstellungen.h - Im Flash gespeicherte Einstellungen
 *
 * Speicherort: Datei /einst.bin im LittleFS (128 Byte = die drei Blöcke hintereinander).
 * Gespeichert wird stromausfallsicher: /einst.neu schreiben, zurücklesen, auf /einst.bin
 * umbenennen (LittleFS ersetzt atomar). Ohne Dateisystem und als Rückfallebene beim Laden
 * (ältere Firmware) dient die EEPROM-Emulation (256 Byte):
 *   Adresse  0: Einstellungen (32 Byte, Magic "WLZ1")
 *   Adresse 64: MotorEinst    (64 Byte, Magic "MOT1")
 *   Adresse 128: PresseEinst  (32 Byte, Magic "PRS1")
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
constexpr uint16_t FILTER_STANDARD_MS = 200;     // Standard: 0,2 s

// Im Flash gespeicherte Einstellungen (32 Byte, ohne Füllbytes)
struct Einstellungen {
  uint32_t magic;
  uint32_t version;
  double   tara;          // Nullpunkt in Counts
  float    faktor;        // Counts pro Gramm (vorzeichenbehaftet)
  uint16_t filterMs;      // Glättung: gleitender Mittelwert über filterMs Millisekunden (0 = aus)
  uint8_t  kalibriert;    // 1 = Faktor stammt aus Kalibrierung/Eingabe
  uint8_t  drateCode;     // DRATE-Register
  uint8_t  modus;         // Ausgabemodus
  uint8_t  einrichtung;   // Erstinbetriebnahme: Bits EINR_* (0 in älteren Blöcken = nichts erledigt)
  uint16_t nachg1000;     // Nachgiebigkeit von Rahmen + Matrize in 0,001 µm/N für den Ausgleich beim Setzen
                          // ('mp nachg', 0 = aus; 0 in älteren Blöcken)
  uint32_t crc;
};
static_assert(sizeof(Einstellungen) == 32, "Einstellungen muessen 32 Byte gross sein");

// Bits in Einstellungen::einrichtung (Befehl 'einr', Einrichtungs-Assistent /einrichtung)
constexpr uint8_t EINR_ANTRIEB_GEPRUEFT = 0x01;   // Richtung und Weg je mm am Antrieb bestätigt ('einr antrieb ok');
                                                  // ohne: kein 'mot kal', kein Pressen (außer Simulation).
                                                  // 'mp spmm/dir/inv' mit neuem Wert löscht das Bit.
constexpr uint8_t EINR_FERTIG           = 0x02;   // Einrichtungs-Assistent abgeschlossen ('einr fertig')

// Antrieb-Einstellungen im Flash (eigener Block ab Adresse 64, 64 Byte)
struct MotorEinst {
  uint32_t magic;
  uint32_t version;
  float    schritteProMm;   // 0 = nicht eingerichtet -> keine Bewegung
  float    vSuchMmS;        // Kontaktsuche und Überlauf
  float    vFahrtMmS;       // Tippbetrieb und Rückfahrt
  float    accMmS2;
  float    hubMm;           // maximaler Suchweg
  float    kontaktG;        // Laständerung, die als Kontakt gilt
  float    maxKraftG;       // Abwärtsfahrt stoppt sofort ab dieser Kraft (max. Nennlast)
  int32_t  ueberSchritte;   // Überlauf nach dem Kontakt
  uint8_t  dirAb;           // DIR-Pegel für "ab"
  uint8_t  invertiert;      // PUL/DIR/ENA invertiert
  uint8_t  enaModus;        // 0 aus, 1 Opto an = Motor aus, 2 Opto an = Motor ein
  uint8_t  almModus;        // 0 aus, 1 Alarm bei LOW, 2 Alarm bei HIGH
  uint8_t  kalGueltig;      // Ergebnis der letzten Endpunkt-Kalibrierung vorhanden
  uint8_t  kalGrund;        // 1 = Überlauf erreicht, 2 = Maximalkraft erreicht
  uint16_t kalRueck100;     // Rückstellweg nach dem Kalibrieren in 0,01 mm über dem Werkzeug-Endpunkt (0 = Startposition)
  int32_t  kalTiefe;        // Schritte vom Start bis zum Kontakt
  int32_t  kalEnde;         // Schritte vom Kontakt bis zum Endpunkt
  float    kalKraftG;       // Kraft am Endpunkt
  uint32_t crc;
};
static_assert(sizeof(MotorEinst) == 64, "MotorEinst muss 64 Byte gross sein");

// Pressvorgang (eigener Block ab Adresse 128, 32 Byte)
struct PresseEinst {
  uint32_t magic;
  uint32_t version;
  float    anfahrtMm;       // Eilgang bis so viele mm über dem Werkzeug-Endpunkt, danach Pressgeschwindigkeit
  float    vPressMmS;       // Pressgeschwindigkeit
  uint32_t haltMs;          // Haltezeit am Endpunkt
  float    vAnfahrtMmS;     // Anfahrt bis zum Anfahrpunkt (0 in älteren Blöcken = PRESSE_V_STANDARD_MMS)
  float    vRueckMmS;       // Rückfahrt nach dem Pressen (0 in älteren Blöcken = PRESSE_V_STANDARD_MMS)
  uint32_t crc;
};
static_assert(sizeof(PresseEinst) == 32, "PresseEinst muss 32 Byte gross sein");

// WLAN-Zugangsdaten (/wlan.bin, 128 Byte). Leere SSID = keine Zugangsdaten -> Einrichtungs-Hotspot.
constexpr size_t WLAN_SSID_MAX     = 32;   // ohne Nullbyte
constexpr size_t WLAN_PASSWORT_MAX = 63;   // WPA2: 8..63 Zeichen, leer = offenes Netz
constexpr size_t WLAN_NAME_MAX     = 22;   // Gerätename (mDNS): a-z, 0-9, '-'
struct WlanZugang {
  uint32_t magic;
  char     ssid[WLAN_SSID_MAX + 1];
  char     passwort[WLAN_PASSWORT_MAX + 1];
  char     name[WLAN_NAME_MAX + 1];
  uint32_t crc;                     // 4 + 33 + 64 + 23 + 4 = 128 Byte, keine Füllbytes
};
static_assert(sizeof(WlanZugang) == 128, "WlanZugang muss 128 Byte gross sein");

extern Einstellungen cfg;
extern MotorEinst    mot;
extern PresseEinst   pres;

void standardEinstellungen();
void motorStandard();
void presseStandard();
void einstellungenStarten();        // nach sitzungenStarten(): Blöcke laden bzw. Standardwerte, melden
bool speichereEinstellungen();      // alle Blöcke mit CRC schreiben
bool wlanZugangLaden(WlanZugang &z);              // false: keine gültige /wlan.bin (z unverändert)
bool wlanZugangSpeichern(WlanZugang &z);          // setzt magic/crc; false im Antriebslauf oder ohne Dateisystem
bool wlanZugangLoeschen();                        // /wlan.bin entfernen (false im Antriebslauf)
