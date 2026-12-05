#include "webserver.h"

#include <WebServer.h>
#include <math.h>
#include <stdarg.h>
#include "../konfig.h"
#include "../meldung.h"
#include "../einstellungen.h"
#include "../adc.h"
#include "../filter.h"
#include "../auftraege.h"
#include "../motor.h"
#include "../befehle.h"
#include "../presse.h"
#include "../verarbeitung.h"
#include "../watchdog.h"
#include "livedaten.h"
#include "wlan.h"
// gzip-Fassungen der Seiten (erzeugt von tools/seiten_packen.py aus seiten/*.h)
#include "seiten/gz/webstil_gz.h"
#include "seiten/gz/webui_gz.h"
#include "seiten/gz/sprache_gz.h"
#include "seiten/gz/einrichtung_gz.h"

static WebServer server(80);
static char      jsonPuf[1400];
static uint16_t  jsonLen = 0;

// ===========================================================================
// JSON gepuffert und chunked senden
// ===========================================================================
WebServer &webServer() { return server; }

void jsonFlush() {
  if (jsonLen == 0) return;
  server.sendContent(jsonPuf, jsonLen);
  jsonLen = 0;
}

// Maskierung: der ganze Text wird zum Inhalt eines JSON-Strings (MCP verpackt das Ergebnis-JSON als Text)
static bool jsonMaskiert = false;

void jsonMaskierung(bool an) { jsonMaskiert = an; }

static inline void jsonByte(char c) {
  if (jsonLen >= sizeof(jsonPuf)) jsonFlush();
  jsonPuf[jsonLen++] = c;
}

static void jsonSchreiben(const char *p, size_t n) {
  if (!jsonMaskiert) {
    while (n > 0) {
      if (jsonLen >= sizeof(jsonPuf)) jsonFlush();
      const size_t k = min(n, sizeof(jsonPuf) - jsonLen);
      memcpy(jsonPuf + jsonLen, p, k);
      jsonLen = (uint16_t)(jsonLen + k);
      p += k;
      n -= k;
    }
    return;
  }
  for (; n > 0; p++, n--) {
    const char c = *p;
    if (c == '"' || c == '\\') { jsonByte('\\'); jsonByte(c); }
    else if (c == '\n')        { jsonByte('\\'); jsonByte('n'); }
    else if (c == '\t')        { jsonByte('\\'); jsonByte('t'); }
    else if ((uint8_t)c >= 0x20) jsonByte(c);       // UTF-8 bleibt, andere Steuerzeichen weglassen
  }
}

void jsonf(const char *fmt, ...) {
  char tmp[256];
  va_list ap;
  va_start(ap, fmt);
  int n = vsnprintf(tmp, sizeof(tmp), fmt, ap);
  va_end(ap);
  if (n <= 0) return;
  if (n >= (int)sizeof(tmp)) n = sizeof(tmp) - 1;
  jsonSchreiben(tmp, (size_t)n);
}

void jsonText(const char *s, size_t n) {
  jsonSchreiben(s, n);
}

// Ein Zeichen als Teil eines JSON-Strings (mit Escape)
void jsonZeichen(char c) {
  char e[2];
  if (c == '"' || c == '\\') { e[0] = '\\'; e[1] = c; jsonSchreiben(e, 2); }
  else if (c == '\n')        { e[0] = '\\'; e[1] = 'n'; jsonSchreiben(e, 2); }
  else if ((uint8_t)c >= 0x20 && (uint8_t)c < 0x7F) jsonSchreiben(&c, 1);
  // andere Steuerzeichen (z. B. '\r') weglassen
}

// Antwort mit unbekannter Länge beginnen (chunked); danach jsonf/jsonZeichen, Ende mit jsonEnde()
void jsonStart(const char *typ) {
  jsonMaskiert = false;
  server.sendHeader("Cache-Control", "no-store");
  server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server.send(200, typ, "");
  jsonLen = 0;
}

void jsonEnde() {
  jsonFlush();
  server.sendContent("");                                  // Ende der chunked-Antwort
}

// ===========================================================================
// Seiten (gzip, stückweise)
// ===========================================================================
void webHintergrund() {
  watchdogFuettern();
  messwerteAbholen();
  presseSchritt();                                         // Aufzeichnungsring der Pressung leeren
}

// Seiten gehen auch während einer Pressung oder Fahrt: in Stücken von 2 KB, dazwischen leert
// webHintergrund() die Ringpuffer (ADC und Pressaufzeichnung), damit keine Probe verloren geht.
void webSeiteSenden(const char *typ, const uint8_t *gz, size_t laenge, const char *cache) {
  static constexpr size_t STUECK = 2048;
  if (cache) server.sendHeader("Cache-Control", cache);
  server.sendHeader("Content-Encoding", "gzip");
  server.setContentLength(laenge);
  server.send(200, typ, "");
  for (size_t ab = 0; ab < laenge; ab += STUECK) {
    server.sendContent((const char *)gz + ab, min(STUECK, laenge - ab));
    webHintergrund();
  }
}

// ===========================================================================
// Routen
// ===========================================================================
// Seite „Waage & Antrieb“ (webui.h); die Hauptseite / liefert presse_web.cpp
static void webSeite() {
  webSeiteSenden("text/html; charset=utf-8", WEBUI_HTML_GZ, WEBUI_HTML_GZ_LAENGE);
}

// Einrichtungs-Assistent (einrichtung.h): Erstinbetriebnahme WLAN -> Waage -> Antrieb
static void webEinrichtung() {
  webSeiteSenden("text/html; charset=utf-8", EINRICHTUNG_HTML_GZ, EINRICHTUNG_HTML_GZ_LAENGE, "no-store");
}

// 5 Minuten zwischenspeichern: nach einem Firmware-Update ist neues CSS spätestens dann aktiv
static void webStil() {
  webSeiteSenden("text/css; charset=utf-8", WEBUI_CSS_GZ, WEBUI_CSS_GZ_LAENGE, "max-age=300");
}

// Sprachwahl und englische Texte beider Seiten (sprache.h), zwischengespeichert wie das CSS
static void webSprache() {
  webSeiteSenden("text/javascript; charset=utf-8", WEB_SPRACHE_JS_GZ, WEB_SPRACHE_JS_GZ_LAENGE, "max-age=300");
}

static void webDaten() {
  // --- welche Punkte? ---
  const uint32_t pz = punktZaehler;
  uint32_t ab = server.hasArg("p") ? strtoul(server.arg("p").c_str(), nullptr, 10) : UINT32_MAX;
  if (ab > pz) ab = (pz > 250) ? pz - 250 : 0;            // erster Abruf oder Pico neu gestartet
  if (pz - ab > PUNKTE_GROESSE) ab = pz - PUNKTE_GROESSE;  // zu alt -> verloren
  uint32_t bis = pz;
  bool mehr = false;
  if (bis - ab > 300) { bis = ab + 300; mehr = true; }

  // --- welcher Log-Text? ---
  const uint32_t lz = webLogPos;
  uint32_t lab = server.hasArg("l") ? strtoul(server.arg("l").c_str(), nullptr, 10) : UINT32_MAX;
  if (lab > lz) lab = (lz > 2000) ? lz - 2000 : 0;
  if (lz - lab > WEBLOG_GROESSE) lab = lz - WEBLOG_GROESSE;
  uint32_t lbis = lz;
  if (lbis - lab > 3000) { lbis = lab + 3000; mehr = true; }

  server.sendHeader("Cache-Control", "no-store");
  server.setContentLength(CONTENT_LENGTH_UNKNOWN);         // chunked senden
  server.send(200, "application/json", "");
  jsonLen = 0;

  jsonf("{\"t\":%lu,\"cfg\":{\"rate\":%g,\"stufe\":%g,\"uv\":%.9g,\"tara\":%.3f,\"faktor\":%.6f,\"kal\":%u,"
        "\"filter\":%g,\"filter_ist\":%.4f,\"modus\":%u,\"pga\":%u,\"nennlast\":%.0f,\"gl\":%lu,\"einr\":%u},",
        (unsigned long)millis(), ads.sampleRate(), ads.stufe(), ads.microvoltsPerCount(), cfg.tara, cfg.faktor,
        cfg.kalibriert, cfg.filterMs / 1000.0, cfg.filterMs ? filterSekunden() : 0.0, cfg.modus, ads.gain(),
        NENNLAST_G, (unsigned long)graphLaenge, cfg.einrichtung);
  jsonf("\"ok\":%u,\"kont\":%u,\"w\":%.2f,\"auftrag\":%u,\"verl\":%lu,\"ringmax\":%lu,\"rssi\":%ld,\"ws\":%g,",
        adsOk ? 1 : 0, ads.isContinuous() ? 1 : 0, filterMittel(), auftragLaeuft() ? 1 : 0,
        (unsigned long)ads.overruns(), (unsigned long)ads.ringMaximum(), wlanRssi(), webStatSek);

  {  // Antrieb
    const antrieb::Status s = antrieb::status();
    const double fa = fabs((double)cfg.faktor);
    jsonf("\"mot\":{\"ok\":%u,\"z\":\"%s\",\"lauf\":%u,\"pos\":%ld,\"spmm\":%g,\"ref\":%u,\"alm\":%u,"
          "\"enam\":%u,\"ena\":%u,\"stopp\":\"%s\",\"last\":%.1f,",
          mot.schritteProMm > 0.0f ? 1 : 0, antrieb::zustandText(s.zustand), antrieb::beschaeftigt() ? 1 : 0,
          (long)s.position, mot.schritteProMm, s.referenziert ? 1 : 0, s.alarm ? 1 : 0,
          mot.enaModus, s.enaEin ? 1 : 0, antrieb::stoppText(s.letzterStopp), s.lastCounts / fa);
    jsonf("\"vs\":%g,\"vf\":%g,\"kg\":%g,\"fmax\":%g,\"ue\":%ld,\"hub\":%g,"
          "\"kal\":%u,\"kt\":%ld,\"ke\":%ld,\"kk\":%.1f,\"kgr\":%u,\"akt\":%u,\"dir\":%u,\"alm_m\":%u,\"kr\":%.2f},",
          mot.vSuchMmS, mot.vFahrtMmS, mot.kontaktG, motorMaxKraftG(), (long)mot.ueberSchritte, mot.hubMm,
          mot.kalGueltig, (long)mot.kalTiefe, (long)mot.kalEnde, mot.kalKraftG, mot.kalGrund,
          motorEndpunktAktuell() ? 1u : 0u, mot.dirAb, mot.almModus, mot.kalRueck100 * 0.01);
  }

  if (webErgId > 0) {
    const RauschErgebnis &e = webErg;
    jsonf("\"st\":{\"id\":%lu,\"n\":%lu,\"mittel\":%.3f,\"sigma\":%.4f,\"pp\":%ld,\"s10\":%.4f,"
          "\"b\":%lu,\"ri\":%.3f,\"verl\":%lu,\"clip\":%u,\"sg\":%.4f},",
          (unsigned long)webErgId, (unsigned long)e.n, e.mittel, e.sigma, (long)(e.maximum - e.minimum),
          e.sigma10, (unsigned long)e.bloecke, e.rateIst, (unsigned long)e.verloren, e.clip ? 1 : 0,
          webErgGlatt);
  } else {
    jsonf("\"st\":null,");
  }

  jsonf("\"p\":[");
  for (uint32_t i = ab; i < bis; i++) {
    const Punkt &p = punkte[i & (PUNKTE_GROESSE - 1)];
    jsonf("%s[%lu,%.2f,%ld,%ld,%.2f]", (i == ab) ? "" : ",", (unsigned long)p.tMs, (double)p.mittel,
          (long)p.minimum, (long)p.maximum, (double)p.geglaettet);
  }
  jsonf("],\"pn\":%lu,\"mehr\":%u,\"ln\":%lu,\"log\":\"", (unsigned long)bis, mehr ? 1 : 0, (unsigned long)lbis);
  for (uint32_t i = lab; i < lbis; i++) jsonZeichen(webLog[i & (WEBLOG_GROESSE - 1)]);
  jsonf("\"}");
  jsonFlush();
  server.sendContent("");                                  // Ende der chunked-Antwort
}

// Schreibende Anfrage nur per POST mit Kopfzeile "X-Waegezelle: 1" (siehe webserver.h)
bool webSchreibenErlaubt() {
  if (server.method() == HTTP_POST && server.header("X-Waegezelle") == "1") return true;
  server.send(403, "text/plain", "Nur POST mit Kopfzeile X-Waegezelle: 1");
  return false;
}

static void webBefehl() {
  if (!webSchreibenErlaubt()) return;
  if (!server.hasArg("c")) {
    server.send(400, "text/plain", "Parameter c fehlt");
    return;
  }
  char puf[BEFEHL_MAX_LAENGE];
  strncpy(puf, server.arg("c").c_str(), sizeof(puf) - 1);
  puf[sizeof(puf) - 1] = '\0';
  server.send(200, "text/plain", "ok");     // erst antworten (z. B. vor 'wlan aus')
  // Passwort nicht ins Protokoll (das jeder im Netz in der Weboberfläche sieht)
  if (strncasecmp(puf, "wlan pw", 7) == 0 && (puf[7] == ' ' || puf[7] == '\0')) meld.println(F("> wlan pw ***   (Web)"));
  else meld.printf("> %s   (Web)\n", puf);
  verarbeiteBefehl(puf);
}

// ===========================================================================
void webserverStarten() {
  server.on("/geraet", HTTP_GET, webSeite);
  server.on("/einrichtung", HTTP_GET, webEinrichtung);
  server.on("/stil.css", HTTP_GET, webStil);
  server.on("/sprache.js", HTTP_GET, webSprache);
  server.on("/daten", HTTP_GET, webDaten);
  server.on("/cmd", HTTP_POST, webBefehl);
  presseWebRouten();               // Hauptseite / (Setzen, Auswertung, Einstellungen), Sitzungen, Export
  wlanWebRouten();                 // WLAN-Einrichtung, Hotspot-Filter (wlan_web.cpp)
  mcpWebRouten();                  // MCP-Schnittstelle für KI-Agenten (mcp_web.cpp)
  server.onNotFound([]() { server.send(404, "text/plain", "Nicht gefunden"); });
  server.collectHeaders("X-Waegezelle", "Origin");   // sonst speichert der Server die Kopfzeilen nicht
  server.enableDelay(false);       // handleClient() soll die Messwertverarbeitung nicht bremsen
  server.begin();
}

void webserverBearbeiten() {
  server.handleClient();
}
