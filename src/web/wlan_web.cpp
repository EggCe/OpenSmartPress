/*
 * wlan_web.cpp - Routen der WLAN-Einrichtung (Seite /wlan)
 *
 *   GET  /wlan          Seite (seiten/wlan_seite.h)
 *   GET  /wlan/status   JSON: hs (Hotspot offen), hsssid, hsip, aus (s bis der Hotspot schließt),
 *                       verb, zug (Zugangsdaten da), ssid, name, ip, rssi, vers (Versuche),
 *                       fehler (0 -, 1 Netz nicht gefunden, 2 Passwort falsch, 3 fehlgeschlagen),
 *                       hier (Anfrage kam über den Hotspot). Das Passwort wird nie gesendet.
 *   GET  /wlan/netze    JSON: {"such":1} während der Suche, sonst {"such":0,"n":[[ssid,rssi,offen],...]}
 *   POST /wlan          a=suchen | speichern (ssid, pw optional = bisheriges behalten, name) |
 *                       hotspot_an | hotspot_aus | vergessen. Fehler: 4xx mit Text (ASCII, deutsch).
 */
#include <WiFi.h>
#include "webserver.h"
#include "wlan.h"
#include "seiten/gz/wlan_seite_gz.h"   // gzip-Fassung von seiten/wlan_seite.h (tools/seiten_packen.py)

static void webWlanSeite() {
  webSeiteSenden("text/html; charset=utf-8", WLAN_HTML_GZ, WLAN_HTML_GZ_LAENGE, "no-store");
}

// JSON-String mit Escape; UTF-8 (z. B. Umlaute in SSIDs) bleibt erhalten, Steuerzeichen fallen weg
static void jsonText(const char *s) {
  char puf[2 * 32 + 3];
  size_t n = 0;
  puf[n++] = '"';
  for (; *s && n < sizeof(puf) - 3; s++) {
    const char c = *s;
    if (c == '"' || c == '\\') { puf[n++] = '\\'; puf[n++] = c; }
    else if ((uint8_t)c >= 0x20 && c != 0x7F) puf[n++] = c;
  }
  puf[n++] = '"';
  puf[n] = '\0';
  jsonf("%s", puf);
}

static void webWlanStatus() {
  WebServer &server = webServer();
  const WlanStatus s = wlanStatus();
  jsonStart();
  jsonf("{\"hs\":%u,\"hsssid\":", s.hotspot ? 1 : 0);
  jsonText(s.hotspotSsid);
  jsonf(",\"hsip\":\"%s\",\"aus\":%u,\"verb\":%u,\"zug\":%u,\"ssid\":", s.hotspot ? s.hotspotIp.toString().c_str() : "",
        s.hotspotAusS, s.verbunden ? 1 : 0, s.zugang ? 1 : 0);
  jsonText(s.ssid);
  jsonf(",\"name\":\"%s\",\"ip\":\"%s\",\"rssi\":%ld,\"vers\":%u,\"fehler\":%u,\"hier\":%u}", s.name,
        s.verbunden ? s.ip.toString().c_str() : "", s.rssi, s.versuche, s.fehler,
        wlanHotspotAnfrage(server.client().localIP()) ? 1 : 0);
  jsonEnde();
}

static void webWlanNetze() {
  const int n = wlanSucheErgebnis();
  jsonStart();
  if (n < 0) { jsonf("{\"such\":1}"); jsonEnde(); return; }
  jsonf("{\"such\":0,\"n\":[");
  // Die Suche liefert jeden Zugangspunkt (BSSID) einzeln: je SSID nur den stärksten
  bool erster = true;
  uint8_t gesendet = 0;
  for (int i = 0; i < n && gesendet < 30; i++) {
    const char *ssid = WiFi.SSID(i);
    if (!ssid || !ssid[0]) continue;               // verstecktes Netz
    const int32_t rssi = WiFi.RSSI(i);
    bool besser = false;
    for (int k = 0; k < n && !besser; k++) {
      if (k == i) continue;
      const char *a = WiFi.SSID(k);
      if (a && strcmp(a, ssid) == 0) {
        const int32_t r = WiFi.RSSI(k);
        besser = r > rssi || (r == rssi && k < i);
      }
    }
    if (besser) continue;
    jsonf("%s[", erster ? "" : ",");
    jsonText(ssid);
    jsonf(",%ld,%u]", (long)rssi, WiFi.encryptionType(i) == ENC_TYPE_NONE ? 1 : 0);
    erster = false;
    gesendet++;
  }
  jsonf("]}");
  jsonEnde();
}

static void webWlanAktion() {
  if (!webSchreibenErlaubt()) return;
  WebServer &server = webServer();
  const String a = server.arg("a");
  if (a == "suchen") {
    if (!wlanSucheStarten()) { server.send(409, "text/plain", "Antrieb faehrt"); return; }
  } else if (a == "speichern") {
    const String ssid = server.arg("ssid"), pw = server.arg("pw"), name = server.arg("name");
    const char *f = wlanZugangSetzen(ssid.c_str(), server.hasArg("pw") ? pw.c_str() : nullptr,
                                     server.hasArg("name") ? name.c_str() : nullptr);
    if (f) { server.send(400, "text/plain", f); return; }
  } else if (a == "hotspot_an") {
    wlanHotspotOeffnen();
  } else if (a == "hotspot_aus") {
    wlanHotspotSchliessen();
  } else if (a == "vergessen") {
    if (!wlanVergessen()) { server.send(409, "text/plain", "Antrieb faehrt"); return; }
  } else {
    server.send(400, "text/plain", "Unbekannte Aktion");
    return;
  }
  server.send(200, "text/plain", "ok");
}

// Über den Einrichtungs-Hotspot nur die WLAN-Seite: jede andere Anfrage (auch die Prüfadressen,
// mit denen Handys eine Anmeldeseite erkennen) bekommt eine Umleitung auf http://<Hotspot-IP>/wlan.
// Der Haken läuft nach der ersten Zeile der Anfrage, vor dem Lesen der Kopfzeilen.
static HTTPServer::ClientFuture hotspotFilter(const String &methode, const String &url, WiFiClient *client,
                                              HTTPServer::ContentTypeFunction) {
  (void)methode;
  if (!client || !wlanHotspotAnfrage(client->localIP())) return HTTPServer::CLIENT_REQUEST_CAN_CONTINUE;
  if (url == "/wlan" || url.startsWith("/wlan/") || url == "/stil.css" || url == "/sprache.js")
    return HTTPServer::CLIENT_REQUEST_CAN_CONTINUE;
  while (client->available()) client->read();      // Rest der Anfrage verwerfen (sonst TCP-Reset)
  client->print("HTTP/1.1 302 Found\r\nLocation: http://");
  client->print(wlanStatus().hotspotIp.toString());
  client->print("/wlan\r\nCache-Control: no-store\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
  client->flush();
  return HTTPServer::CLIENT_MUST_STOP;
}

void wlanWebRouten() {
  WebServer &server = webServer();
  server.on("/wlan", HTTP_GET, webWlanSeite);
  server.on("/wlan", HTTP_POST, webWlanAktion);
  server.on("/wlan/status", HTTP_GET, webWlanStatus);
  server.on("/wlan/netze", HTTP_GET, webWlanNetze);
  server.addHook(hotspotFilter);
}
