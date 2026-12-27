/*
 * wlan_web.cpp - Routes of the WLAN setup (page /wlan)
 *
 *   GET  /wlan          page (seiten/wlan_seite.h)
 *   GET  /wlan/status   JSON: hs (hotspot open), hsssid, hsip, aus (s until the hotspot closes),
 *                       verb, zug (credentials present), ssid, name, ip, rssi, vers (attempts),
 *                       fehler (0 -, 1 network not found, 2 wrong password, 3 failed),
 *                       hier (the request came through the hotspot). The password is never sent.
 *   GET  /wlan/netze    JSON: {"such":1} during the scan, otherwise {"such":0,"n":[[ssid,rssi,open],...]}
 *   POST /wlan          a=suchen | speichern (ssid, pw optional = keep the existing one, name) |
 *                       hotspot_an | hotspot_aus | vergessen. Error: 4xx with text (ASCII, German).
 */
#include <WiFi.h>
#include "webserver.h"
#include "wlan.h"
#include "seiten/gz/wlan_seite_gz.h"   // gzip version of seiten/wlan_seite.h (tools/seiten_packen.py)

static void webWifiPage() {
  webSendPage("text/html; charset=utf-8", WLAN_HTML_GZ, WLAN_HTML_GZ_LAENGE, "no-store");
}

// JSON string with escape; UTF-8 (e.g. umlauts in SSIDs) is kept, control characters are dropped
static void jsonText(const char *s) {
  char buf[2 * 32 + 3];
  size_t n = 0;
  buf[n++] = '"';
  for (; *s && n < sizeof(buf) - 3; s++) {
    const char c = *s;
    if (c == '"' || c == '\\') { buf[n++] = '\\'; buf[n++] = c; }
    else if ((uint8_t)c >= 0x20 && c != 0x7F) buf[n++] = c;
  }
  buf[n++] = '"';
  buf[n] = '\0';
  jsonf("%s", buf);
}

static void webWifiStatus() {
  WebServer &server = webServer();
  const WifiState s = wifiStatus();
  jsonStart();
  jsonf("{\"hs\":%u,\"hsssid\":", s.hotspot ? 1 : 0);
  jsonText(s.hotspotSsid);
  jsonf(",\"hsip\":\"%s\",\"aus\":%u,\"verb\":%u,\"zug\":%u,\"ssid\":", s.hotspot ? s.hotspotIp.toString().c_str() : "",
        s.hotspotOffS, s.connected ? 1 : 0, s.credentials ? 1 : 0);
  jsonText(s.ssid);
  jsonf(",\"name\":\"%s\",\"ip\":\"%s\",\"rssi\":%ld,\"vers\":%u,\"fehler\":%u,\"hier\":%u}", s.name,
        s.connected ? s.ip.toString().c_str() : "", s.rssi, s.attempts, s.error,
        wifiHotspotRequest(server.client().localIP()) ? 1 : 0);
  jsonEnd();
}

static void webWifiNetworks() {
  const int n = wifiScanResult();
  jsonStart();
  if (n < 0) { jsonf("{\"such\":1}"); jsonEnd(); return; }
  jsonf("{\"such\":0,\"n\":[");
  // The scan returns every access point (BSSID) separately: only the strongest per SSID
  bool first = true;
  uint8_t sent = 0;
  for (int i = 0; i < n && sent < 30; i++) {
    const char *ssid = WiFi.SSID(i);
    if (!ssid || !ssid[0]) continue;               // hidden network
    const int32_t rssi = WiFi.RSSI(i);
    bool better = false;
    for (int k = 0; k < n && !better; k++) {
      if (k == i) continue;
      const char *a = WiFi.SSID(k);
      if (a && strcmp(a, ssid) == 0) {
        const int32_t r = WiFi.RSSI(k);
        better = r > rssi || (r == rssi && k < i);
      }
    }
    if (better) continue;
    jsonf("%s[", first ? "" : ",");
    jsonText(ssid);
    jsonf(",%ld,%u]", (long)rssi, WiFi.encryptionType(i) == ENC_TYPE_NONE ? 1 : 0);
    first = false;
    sent++;
  }
  jsonf("]}");
  jsonEnd();
}

static void webWifiAction() {
  if (!webWriteAllowed()) return;
  WebServer &server = webServer();
  const String a = server.arg("a");
  if (a == "suchen") {
    if (!wifiScanStart()) { server.send(409, "text/plain", "Antrieb faehrt"); return; }
  } else if (a == "speichern") {
    const String ssid = server.arg("ssid"), pw = server.arg("pw"), name = server.arg("name");
    const char *f = setWifiCredentials(ssid.c_str(), server.hasArg("pw") ? pw.c_str() : nullptr,
                                     server.hasArg("name") ? name.c_str() : nullptr);
    if (f) { server.send(400, "text/plain", f); return; }
  } else if (a == "hotspot_an") {
    wifiHotspotOpen();
  } else if (a == "hotspot_aus") {
    wifiHotspotClose();
  } else if (a == "vergessen") {
    if (!wifiForget()) { server.send(409, "text/plain", "Antrieb faehrt"); return; }
  } else {
    server.send(400, "text/plain", "Unbekannte Aktion");
    return;
  }
  server.send(200, "text/plain", "ok");
}

// Only the WLAN page through the setup hotspot: every other request (including the test addresses
// phones use to detect a captive portal) is redirected to http://<hotspot IP>/wlan.
// The hook runs after the first line of the request, before the headers are read.
static HTTPServer::ClientFuture hotspotFilter(const String &methodName, const String &url, WiFiClient *client,
                                              HTTPServer::ContentTypeFunction) {
  (void)methodName;
  if (!client || !wifiHotspotRequest(client->localIP())) return HTTPServer::CLIENT_REQUEST_CAN_CONTINUE;
  if (url == "/wlan" || url.startsWith("/wlan/") || url == "/stil.css" || url == "/sprache.js")
    return HTTPServer::CLIENT_REQUEST_CAN_CONTINUE;
  while (client->available()) client->read();      // discard the rest of the request (otherwise TCP reset)
  client->print("HTTP/1.1 302 Found\r\nLocation: http://");
  client->print(wifiStatus().hotspotIp.toString());
  client->print("/wlan\r\nCache-Control: no-store\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
  client->flush();
  return HTTPServer::CLIENT_MUST_STOP;
}

void wifiWebRoutes() {
  WebServer &server = webServer();
  server.on("/wlan", HTTP_GET, webWifiPage);
  server.on("/wlan", HTTP_POST, webWifiAction);
  server.on("/wlan/status", HTTP_GET, webWifiStatus);
  server.on("/wlan/netze", HTTP_GET, webWifiNetworks);
  server.addHook(hotspotFilter);
}
