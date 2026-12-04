/*
 * webserver.h - HTTP-Server der Weboberfläche (nur Kern 0)
 *
 *   GET  /geraet    Waage & Antrieb, Diagnose und Protokoll (seiten/webui.h; im Browser nur im Entwicklermodus)
 *   GET  /einrichtung  Einrichtungs-Assistent: Sicherheit, WLAN, Waage, Antrieb, Hub (seiten/einrichtung.h)
 *   GET  /stil.css  gemeinsames Stylesheet (seiten/webstil.h)
 *   GET  /daten     JSON: Konfiguration, Graphpunkte, Statistik, Antrieb, neue Log-Zeilen
 *                   Parameter p/l = ab Punkt/Log-Position
 *   POST /cmd       Parameter c = Befehl (wie im seriellen Monitor)
 *   Hauptseite / (Setzen, Auswertung, Einstellungen) und Sitzungen: siehe presse_web.cpp
 *   POST /mcp       MCP-Schnittstelle (JSON-RPC) für KI-Agenten, nur lesend: siehe mcp_web.cpp
 *   WLAN-Einrichtung (/wlan ...): siehe wlan_web.cpp
 *
 * Schreibende Anfragen (POST /cmd, /sitzung, /zeit, /wlan) brauchen die Kopfzeile
 * "X-Waegezelle: 1" (webSchreibenErlaubt). Eine fremde Webseite kann sie im Browser
 * nicht ohne CORS-Vorabfrage setzen, die der Pico nie beantwortet - so löst kein
 * Link und kein Formular einer anderen Seite eine Fahrt aus (CSRF). Das ist KEIN
 * Passwortschutz: jedes Programm im selben Netz kann die Kopfzeile senden.
 * Ausnahme: POST /mcp ändert nichts (nur lesende Werkzeuge) und braucht die Kopfzeile daher nicht.
 */
#pragma once

#include <WebServer.h>

void webserverStarten();       // Routen eintragen und Server starten
void webserverBearbeiten();    // aus loop(), solange WLAN an ist

// ----- intern für die Routen-Module unter src/web/ -----
WebServer &webServer();
void jsonStart(const char *typ = "application/json");   // chunked-Antwort beginnen
void jsonf(const char *fmt, ...) __attribute__((format(printf, 1, 2)));   // gepuffert senden (max. 255 Zeichen je Aufruf)
void jsonZeichen(char c);                                // ein Zeichen in einem JSON-String (mit Escape)
void jsonText(const char *s, size_t n);                  // beliebig langer Text, unverändert (bzw. maskiert)
// an: alles Folgende wird als Inhalt eines JSON-Strings maskiert (bis aus; jsonStart schaltet aus)
void jsonMaskierung(bool an);
void jsonFlush();
void jsonEnde();
void presseWebRouten();                                  // presse_web.cpp
void wlanWebRouten();                                    // wlan_web.cpp
void mcpWebRouten();                                     // mcp_web.cpp
bool webSchreibenErlaubt();                              // false: 403 schon gesendet
// Seite als gzip in Stücken senden (auch während einer Pressung); cache = Cache-Control oder nullptr
void webSeiteSenden(const char *typ, const uint8_t *gz, size_t laenge, const char *cache = nullptr);
void webHintergrund();                                   // bei langen Antworten: Watchdog, Messwerte, Pressaufzeichnung
