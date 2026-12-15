/*
 * wlan.h - WLAN-Verbindung, mDNS und Einrichtungs-Hotspot (nur Kern 0; arduino-pico ohne FreeRTOS)
 *
 * Zugangsdaten: /wlan.bin im LittleFS (einstellungen.h, WlanZugang), gesetzt über die Seite /wlan,
 * den Einrichtungs-Hotspot oder die Befehle 'wlan netz/pw/name/ok'. Fehlt /wlan.bin, gelten die
 * Werte aus wlan_zugang.h, falls es diese Datei im Sketch-Ordner gibt (Entwicklung).
 *
 * Einrichtungs-Hotspot (offenes WLAN "OpenSmartPress-XXXX", XXXX = Ende der MAC-Adresse):
 *   - an, wenn keine Zugangsdaten da sind, das Netz seit dem Einschalten bzw. seit dem Ändern der
 *     Zugangsdaten 2 Minuten lang nicht erreichbar war, START und STOPP beim Einschalten gedrückt
 *     sind oder per 'wlan hotspot' bzw. Knopf auf der Seite /wlan,
 *   - ein DNS-Server beantwortet jeden Namen mit der eigenen Adresse; über den Hotspot ist nur die
 *     Seite /wlan erreichbar (alles andere wird dorthin umgeleitet, so öffnen Handys sie von selbst),
 *   - aus, 60 s nachdem die Verbindung mit dem eingestellten Netz steht, oder per Knopf/Befehl.
 *     Von Hand geöffnet (Tasten, Befehl, Knopf) bleibt er offen, bis neue Zugangsdaten gespeichert
 *     sind, und schließt sonst erst nach 10 min ohne Gerät im Hotspot bei bestehender Verbindung.
 *
 * Ein Verbindungsversuch blockiert Kern 0 bis zu einige Sekunden (arduino-pico wartet in
 * WiFi.beginNoBlock() auf das Ergebnis). Er läuft deshalb nie, solange der Antrieb fährt, und bei
 * offenem Hotspot nur, wenn kein Gerät mit dem Hotspot verbunden ist (der Funkchip springt dabei
 * zwischen den Kanälen).
 */
#pragma once

#include <Arduino.h>
#include <IPAddress.h>

extern bool wlanAn;            // false nach 'wlan aus'

void wlanStarten(bool einrichten);   // einrichten = Hotspot sofort öffnen (Tasten beim Einschalten)
void wlanSchritt();            // aus loop(): fällige Aktionen, alle 500 ms Verbindung prüfen
void wlanAusschalten();        // erst im nächsten wlanSchritt() (Befehl kann aus HTTP kommen)
void wlanEinschalten();
void wlanInfo();
long wlanRssi();               // 0, wenn nicht verbunden
void wlanBefehl(char *rest);   // Befehl 'wlan ...' ohne das Wort "wlan", Groß-/Kleinschreibung erhalten

// ----- Einrichtung (Seite /wlan, wlan_web.cpp) -----
struct WlanStatus {
  bool        hotspot;         // Einrichtungs-Hotspot offen
  bool        verbunden;       // mit dem eingestellten Netz verbunden (IP vorhanden)
  bool        zugang;          // Zugangsdaten vorhanden
  const char *ssid;            // eingestelltes Netz
  const char *name;            // Gerätename (http://<name>.local)
  const char *hotspotSsid;
  IPAddress   ip;              // im eingestellten Netz
  IPAddress   hotspotIp;
  long        rssi;
  uint16_t    versuche;        // Verbindungsversuche seit dem letzten Ändern der Zugangsdaten
  uint8_t     fehler;          // letzter Versuch: 0 -, 1 Netz nicht gefunden, 2 Passwort falsch, 3 fehlgeschlagen
  uint8_t     hotspotAusS;     // > 0: Hotspot geht in so vielen Sekunden aus
};
WlanStatus wlanStatus();
bool wlanHotspotAnfrage(const IPAddress &lokal);   // Anfrage kam über den Hotspot herein
void wlanHotspotOeffnen();     // im nächsten wlanSchritt()
void wlanHotspotSchliessen();  // im nächsten wlanSchritt()
// Zugangsdaten prüfen, speichern und neu verbinden (im nächsten wlanSchritt()).
// passwort == nullptr: bisheriges behalten (nur bei gleicher SSID), name == nullptr: behalten.
// Rückgabe nullptr = ok, sonst Fehlertext (ASCII).
const char *wlanZugangSetzen(const char *ssid, const char *passwort, const char *name);
bool wlanVergessen();          // Zugangsdaten löschen, Hotspot öffnen
bool wlanSucheStarten();       // Netzsuche im Hintergrund (false: Antrieb fährt)
int  wlanSucheErgebnis();      // -1 läuft noch, sonst Anzahl Einträge (WiFi.SSID(i) usw.)
