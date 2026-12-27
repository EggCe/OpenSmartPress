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
static char      jsonBuf[1400];
static uint16_t  jsonLen = 0;

// ===========================================================================
// JSON gepuffert und chunked senden
// ===========================================================================
WebServer &webServer() { return server; }

void jsonFlush() {
  if (jsonLen == 0) return;
  server.sendContent(jsonBuf, jsonLen);
  jsonLen = 0;
}

// Maskierung: der ganze Text wird zum Inhalt eines JSON-Strings (MCP verpackt das Ergebnis-JSON als Text)
static bool jsonEscaped = false;

void jsonEscaping(bool an) { jsonEscaped = an; }

static inline void jsonByte(char c) {
  if (jsonLen >= sizeof(jsonBuf)) jsonFlush();
  jsonBuf[jsonLen++] = c;
}

static void jsonWrite(const char *p, size_t n) {
  if (!jsonEscaped) {
    while (n > 0) {
      if (jsonLen >= sizeof(jsonBuf)) jsonFlush();
      const size_t k = min(n, sizeof(jsonBuf) - jsonLen);
      memcpy(jsonBuf + jsonLen, p, k);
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
  jsonWrite(tmp, (size_t)n);
}

void jsonText(const char *s, size_t n) {
  jsonWrite(s, n);
}

// Ein Zeichen als Teil eines JSON-Strings (mit Escape)
void jsonChar(char c) {
  char e[2];
  if (c == '"' || c == '\\') { e[0] = '\\'; e[1] = c; jsonWrite(e, 2); }
  else if (c == '\n')        { e[0] = '\\'; e[1] = 'n'; jsonWrite(e, 2); }
  else if ((uint8_t)c >= 0x20 && (uint8_t)c < 0x7F) jsonWrite(&c, 1);
  // andere Steuerzeichen (z. B. '\r') weglassen
}

// Antwort mit unbekannter Länge beginnen (chunked); danach jsonf/jsonChar, Ende mit jsonEnd()
void jsonStart(const char *type) {
  jsonEscaped = false;
  server.sendHeader("Cache-Control", "no-store");
  server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server.send(200, type, "");
  jsonLen = 0;
}

void jsonEnd() {
  jsonFlush();
  server.sendContent("");                                  // Ende der chunked-Antwort
}

// ===========================================================================
// Seiten (gzip, stückweise)
// ===========================================================================
void webBackground() {
  watchdogFeed();
  fetchSamples();
  pressStep();                                         // Aufzeichnungsring der Pressung leeren
}

// Seiten gehen auch während einer Pressung oder Fahrt: in Stücken von 2 KB, dazwischen leert
// webBackground() die Ringpuffer (ADC und Pressaufzeichnung), damit keine Probe verloren geht.
void webSendPage(const char *type, const uint8_t *gz, size_t length, const char *cache) {
  static constexpr size_t PIECE = 2048;
  if (cache) server.sendHeader("Cache-Control", cache);
  server.sendHeader("Content-Encoding", "gzip");
  server.setContentLength(length);
  server.send(200, type, "");
  for (size_t from = 0; from < length; from += PIECE) {
    server.sendContent((const char *)gz + from, min(PIECE, length - from));
    webBackground();
  }
}

// ===========================================================================
// Routen
// ===========================================================================
// Seite „Waage & Antrieb“ (webui.h); die Hauptseite / liefert presse_web.cpp
static void webDevicePage() {
  webSendPage("text/html; charset=utf-8", WEBUI_HTML_GZ, WEBUI_HTML_GZ_LAENGE);
}

// Einrichtungs-Assistent (einrichtung.h): Erstinbetriebnahme WLAN -> Waage -> Antrieb
static void webSetup() {
  webSendPage("text/html; charset=utf-8", EINRICHTUNG_HTML_GZ, EINRICHTUNG_HTML_GZ_LAENGE, "no-store");
}

// 5 Minuten zwischenspeichern: nach einem Firmware-Update ist neues CSS spätestens dann aktiv
static void webStyle() {
  webSendPage("text/css; charset=utf-8", WEBUI_CSS_GZ, WEBUI_CSS_GZ_LAENGE, "max-age=300");
}

// Sprachwahl und englische Texte beider Seiten (sprache.h), zwischengespeichert wie das CSS
static void webLanguage() {
  webSendPage("text/javascript; charset=utf-8", WEB_SPRACHE_JS_GZ, WEB_SPRACHE_JS_GZ_LAENGE, "max-age=300");
}

static void webData() {
  // --- welche Punkte? ---
  const uint32_t pointPos = pointCounter;
  uint32_t from = server.hasArg("p") ? strtoul(server.arg("p").c_str(), nullptr, 10) : UINT32_MAX;
  if (from > pointPos) from = (pointPos > 250) ? pointPos - 250 : 0;            // erster Abruf oder Pico neu gestartet
  if (pointPos - from > POINTS_SIZE) from = pointPos - POINTS_SIZE;  // zu alt -> verloren
  uint32_t to = pointPos;
  bool extra = false;
  if (to - from > 300) { to = from + 300; extra = true; }

  // --- welcher Log-Text? ---
  const uint32_t logPos = webLogPos;
  uint32_t logFrom = server.hasArg("l") ? strtoul(server.arg("l").c_str(), nullptr, 10) : UINT32_MAX;
  if (logFrom > logPos) logFrom = (logPos > 2000) ? logPos - 2000 : 0;
  if (logPos - logFrom > WEBLOG_SIZE) logFrom = logPos - WEBLOG_SIZE;
  uint32_t logTo = logPos;
  if (logTo - logFrom > 3000) { logTo = logFrom + 3000; extra = true; }

  server.sendHeader("Cache-Control", "no-store");
  server.setContentLength(CONTENT_LENGTH_UNKNOWN);         // chunked senden
  server.send(200, "application/json", "");
  jsonLen = 0;

  jsonf("{\"t\":%lu,\"cfg\":{\"rate\":%g,\"stufe\":%g,\"uv\":%.9g,\"tara\":%.3f,\"faktor\":%.6f,\"kal\":%u,"
        "\"filter\":%g,\"filter_ist\":%.4f,\"modus\":%u,\"pga\":%u,\"nennlast\":%.0f,\"gl\":%lu,\"einr\":%u},",
        (unsigned long)millis(), ads.sampleRate(), ads.rateName(), ads.microvoltsPerCount(), cfg.tare, cfg.factor,
        cfg.calibrated, cfg.filterMs / 1000.0, cfg.filterMs ? filterSeconds() : 0.0, cfg.mode, ads.gain(),
        RATED_LOAD_G, (unsigned long)graphLength, cfg.setupFlags);
  jsonf("\"ok\":%u,\"kont\":%u,\"w\":%.2f,\"auftrag\":%u,\"verl\":%lu,\"ringmax\":%lu,\"rssi\":%ld,\"ws\":%g,",
        adsOk ? 1 : 0, ads.isContinuous() ? 1 : 0, filterMean(), jobRunning() ? 1 : 0,
        (unsigned long)ads.overruns(), (unsigned long)ads.ringMaximum(), wifiRssi(), webStatSec);

  {  // Antrieb
    const drive::Status s = drive::status();
    const double absFactor = fabs((double)cfg.factor);
    jsonf("\"mot\":{\"ok\":%u,\"z\":\"%s\",\"lauf\":%u,\"pos\":%ld,\"spmm\":%g,\"ref\":%u,\"alm\":%u,"
          "\"enam\":%u,\"ena\":%u,\"stopp\":\"%s\",\"last\":%.1f,",
          mot.stepsPerMm > 0.0f ? 1 : 0, drive::stateText(s.state), drive::busy() ? 1 : 0,
          (long)s.position, mot.stepsPerMm, s.referenced ? 1 : 0, s.alarm ? 1 : 0,
          mot.enaMode, s.enaOn ? 1 : 0, drive::stopText(s.lastStop), s.loadCounts / absFactor);
    jsonf("\"vs\":%g,\"vf\":%g,\"kg\":%g,\"fmax\":%g,\"ue\":%ld,\"hub\":%g,"
          "\"kal\":%u,\"kt\":%ld,\"ke\":%ld,\"kk\":%.1f,\"kgr\":%u,\"akt\":%u,\"dir\":%u,\"alm_m\":%u,\"kr\":%.2f},",
          mot.vSearchMmS, mot.vJogMmS, mot.contactG, motorMaxForceG(), (long)mot.overSteps, mot.strokeMm,
          mot.calValid, (long)mot.calDepth, (long)mot.calEnd, mot.calForceG, mot.calReason,
          motorEndpointCurrent() ? 1u : 0u, mot.dirDown, mot.almMode, mot.calReturn100 * 0.01);
  }

  if (webResultId > 0) {
    const NoiseResult &e = webResult;
    jsonf("\"st\":{\"id\":%lu,\"n\":%lu,\"mittel\":%.3f,\"sigma\":%.4f,\"pp\":%ld,\"s10\":%.4f,"
          "\"b\":%lu,\"ri\":%.3f,\"verl\":%lu,\"clip\":%u,\"sg\":%.4f},",
          (unsigned long)webResultId, (unsigned long)e.n, e.mean, e.sigma, (long)(e.maximum - e.minimum),
          e.sigma10, (unsigned long)e.blocks, e.rateActual, (unsigned long)e.lost, e.clip ? 1 : 0,
          webResultSmooth);
  } else {
    jsonf("\"st\":null,");
  }

  jsonf("\"p\":[");
  for (uint32_t i = from; i < to; i++) {
    const GraphPoint &p = points[i & (POINTS_SIZE - 1)];
    jsonf("%s[%lu,%.2f,%ld,%ld,%.2f]", (i == from) ? "" : ",", (unsigned long)p.tMs, (double)p.mean,
          (long)p.minimum, (long)p.maximum, (double)p.smoothed);
  }
  jsonf("],\"pn\":%lu,\"mehr\":%u,\"ln\":%lu,\"log\":\"", (unsigned long)to, extra ? 1 : 0, (unsigned long)logTo);
  for (uint32_t i = logFrom; i < logTo; i++) jsonChar(webLog[i & (WEBLOG_SIZE - 1)]);
  jsonf("\"}");
  jsonFlush();
  server.sendContent("");                                  // Ende der chunked-Antwort
}

// Schreibende Anfrage nur per POST mit Kopfzeile "X-Waegezelle: 1" (siehe webserver.h)
bool webWriteAllowed() {
  if (server.method() == HTTP_POST && server.header("X-Waegezelle") == "1") return true;
  server.send(403, "text/plain", "Nur POST mit Kopfzeile X-Waegezelle: 1");
  return false;
}

static void webCommand() {
  if (!webWriteAllowed()) return;
  if (!server.hasArg("c")) {
    server.send(400, "text/plain", "Parameter c fehlt");
    return;
  }
  char buf[COMMAND_MAX_LENGTH];
  strncpy(buf, server.arg("c").c_str(), sizeof(buf) - 1);
  buf[sizeof(buf) - 1] = '\0';
  server.send(200, "text/plain", "ok");     // erst antworten (z. B. vor 'wlan aus')
  // Passwort nicht ins Protokoll (das jeder im Netz in der Weboberfläche sieht)
  if (strncasecmp(buf, "wlan pw", 7) == 0 && (buf[7] == ' ' || buf[7] == '\0')) msg.println(F("> wlan pw ***   (Web)"));
  else msg.printf("> %s   (Web)\n", buf);
  processCommand(buf);
}

// ===========================================================================
void webserverStart() {
  server.on("/geraet", HTTP_GET, webDevicePage);
  server.on("/einrichtung", HTTP_GET, webSetup);
  server.on("/stil.css", HTTP_GET, webStyle);
  server.on("/sprache.js", HTTP_GET, webLanguage);
  server.on("/daten", HTTP_GET, webData);
  server.on("/cmd", HTTP_POST, webCommand);
  pressWebRoutes();               // Hauptseite / (Setzen, Auswertung, Einstellungen), Sitzungen, Export
  wifiWebRoutes();                 // WLAN-Einrichtung, Hotspot-Filter (wlan_web.cpp)
  mcpWebRoutes();                  // MCP-Schnittstelle für KI-Agenten (mcp_web.cpp)
  server.onNotFound([]() { server.send(404, "text/plain", "Nicht gefunden"); });
  server.collectHeaders("X-Waegezelle", "Origin");   // sonst speichert der Server die Kopfzeilen nicht
  server.enableDelay(false);       // handleClient() soll die Messwertverarbeitung nicht bremsen
  server.begin();
}

void webserverHandle() {
  server.handleClient();
}
