/*
 * wifi_web.cpp - Routes of the WLAN setup (page /wifi)
 *
 *   GET  /wifi           page (pages/wifi.h)
 *   GET  /wifi/status    JSON: hotspot (open), hs_ssid, hs_ip, closes_in (s until the hotspot closes),
 *                        connected, has_credentials, ssid, name, ip, rssi, attempts,
 *                        error (0 -, 1 network not found, 2 wrong password, 3 failed),
 *                        via_hotspot (the request came through the hotspot). The password is never sent.
 *   GET  /wifi/networks  JSON: {"scanning":1} during the scan, otherwise {"scanning":0,"n":[[ssid,rssi,open],...]}
 *   POST /wifi           a=scan | save (ssid, pw optional = keep the existing one, name) |
 *                        hotspot_on | hotspot_off | forget. Error: 4xx with text (ASCII, English).
 */
#include <WiFi.h>
#include "webserver.h"
#include "wifi_manager.h"
#include "pages/gz/wifi_gz.h"   // gzip version of pages/wifi.h (tools/pack_pages.py)

static void webWifiPage() {
  webSendPage("text/html; charset=utf-8", WIFI_HTML_GZ, WIFI_HTML_GZ_LENGTH, "no-store");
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
  jsonf("{\"hotspot\":%u,\"hs_ssid\":", s.hotspot ? 1 : 0);
  jsonText(s.hotspotSsid);
  jsonf(",\"hs_ip\":\"%s\",\"closes_in\":%u,\"connected\":%u,\"has_credentials\":%u,\"ssid\":", s.hotspot ? s.hotspotIp.toString().c_str() : "",
        s.hotspotOffS, s.connected ? 1 : 0, s.credentials ? 1 : 0);
  jsonText(s.ssid);
  jsonf(",\"name\":\"%s\",\"ip\":\"%s\",\"rssi\":%ld,\"attempts\":%u,\"error\":%u,\"via_hotspot\":%u}", s.name,
        s.connected ? s.ip.toString().c_str() : "", s.rssi, s.attempts, s.error,
        wifiHotspotRequest(server.client().localIP()) ? 1 : 0);
  jsonEnd();
}

static void webWifiNetworks() {
  const int n = wifiScanResult();
  jsonStart();
  if (n < 0) { jsonf("{\"scanning\":1}"); jsonEnd(); return; }
  jsonf("{\"scanning\":0,\"n\":[");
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
  if (a == "scan") {
    if (!wifiScanStart()) { server.send(409, "text/plain", "Drive moving"); return; }
  } else if (a == "save") {
    const String ssid = server.arg("ssid"), pw = server.arg("pw"), name = server.arg("name");
    const char *f = setWifiCredentials(ssid.c_str(), server.hasArg("pw") ? pw.c_str() : nullptr,
                                     server.hasArg("name") ? name.c_str() : nullptr);
    if (f) { server.send(400, "text/plain", f); return; }
  } else if (a == "hotspot_on") {
    wifiHotspotOpen();
  } else if (a == "hotspot_off") {
    wifiHotspotClose();
  } else if (a == "forget") {
    if (!wifiForget()) { server.send(409, "text/plain", "Drive moving"); return; }
  } else {
    server.send(400, "text/plain", "Unknown action");
    return;
  }
  server.send(200, "text/plain", "ok");
}

// Only the WLAN page through the setup hotspot: every other request (including the test addresses
// phones use to detect a captive portal) is redirected to http://<hotspot IP>/wifi.
// The hook runs after the first line of the request, before the headers are read.
static HTTPServer::ClientFuture hotspotFilter(const String &methodName, const String &url, WiFiClient *client,
                                              HTTPServer::ContentTypeFunction) {
  (void)methodName;
  if (!client || !wifiHotspotRequest(client->localIP())) return HTTPServer::CLIENT_REQUEST_CAN_CONTINUE;
  if (url == "/wifi" || url.startsWith("/wifi/") || url == "/style.css" || url == "/language.js")
    return HTTPServer::CLIENT_REQUEST_CAN_CONTINUE;
  while (client->available()) client->read();      // discard the rest of the request (otherwise TCP reset)
  client->print("HTTP/1.1 302 Found\r\nLocation: http://");
  client->print(wifiStatus().hotspotIp.toString());
  client->print("/wifi\r\nCache-Control: no-store\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
  client->flush();
  return HTTPServer::CLIENT_MUST_STOP;
}

void wifiWebRoutes() {
  WebServer &server = webServer();
  server.on("/wifi", HTTP_GET, webWifiPage);
  server.on("/wifi", HTTP_POST, webWifiAction);
  server.on("/wifi/status", HTTP_GET, webWifiStatus);
  server.on("/wifi/networks", HTTP_GET, webWifiNetworks);
  webRedirect("/wlan", "/wifi");                   // former address, for bookmarks
  server.addHook(hotspotFilter);
}
