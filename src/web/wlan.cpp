#include "wlan.h"

#include <WiFi.h>
#include <SimpleMDNS.h>
#include <DNSServer.h>
#include <pico/cyw43_arch.h>
#include "../meldung.h"
#include "../einstellungen.h"
#include "../verarbeitung.h"
#include "../watchdog.h"
#include "../treiber/Antrieb.h"

// Zugangsdaten für die Entwicklung (git-ignoriert, optional). Ohne die Datei startet ein neues Gerät
// im Einrichtungs-Hotspot.
#if __has_include("../../wlan_zugang.h")
#include "../../wlan_zugang.h"
#define WIFI_PRESET 1
#else
#define WIFI_PRESET 0
#endif

static const char NAME_DEFAULT[] = "opensmartpress";

static constexpr uint32_t ATTEMPT_MS        = 3000;    // WiFi-Timeout eines Versuchs (blockiert Kern 0)
static constexpr uint32_t RETRY_MS    = 20000;   // neuer Versuch ohne Hotspot
static constexpr uint32_t RETRY_HS_MS = 60000;   // neuer Versuch bei offenem Hotspot (ohne Gäste)
static constexpr uint32_t FALLBACK_MS      = 120000;  // so lange nie verbunden -> Hotspot
static constexpr uint32_t LINGER_MS       = 60000;   // Hotspot nach erfolgreicher Verbindung noch offen
static constexpr uint32_t MANUAL_IDLE_MS  = 600000;  // von Hand geöffnet, verbunden, ohne Gäste -> zu

bool               wifiOn = true;
static WifiCredentials  credentials;                     // aktive Zugangsdaten (Name leer = NAME_DEFAULT)
static WifiCredentials  draft;                    // Befehle 'wlan netz/pw/name', übernommen mit 'wlan ok'
static bool        draftActive = false;
static bool        wifiConnected = false;
static bool        mdnsActive = false;
static bool        staActive = false;           // Verbindung mit dem eingestellten Netz gestartet
static bool        hotspotOn = false;
static DNSServer  *dns = nullptr;              // nur bei offenem Hotspot (Heap)
static char        hotspotSsid[24] = "";
static bool        connectedSinceSetup = false;   // seit dem Start bzw. dem Ändern der Zugangsdaten
static bool        fallbackDone = false;     // automatischer Hotspot höchstens einmal je Zugangsdaten
static uint32_t    credentialsSinceMs = 0;
static uint32_t    lastAttemptMs = 0;
static uint32_t    hotspotOffMs = 0;           // != 0: Hotspot zu diesem Zeitpunkt schließen
static bool        hotspotKeep = false;      // von Hand geöffnet: schließt nicht schon beim Verbinden
static uint32_t    hotspotGuestMs = 0;          // zuletzt ein Gerät im Hotspot (bzw. noch nicht verbunden)
static uint32_t    guestCheckMs = 0;
static uint16_t    attempts = 0;
static uint8_t     error = 0;
static uint32_t    lastCheckMs = 0;
// Aufträge für den nächsten wifiStep() (Befehle können aus einer HTTP-Anfrage kommen)
static bool        offDue = false, hotspotDue = false, closeDue = false, retryDue = false;

static const char *name() { return credentials.name[0] ? credentials.name : NAME_DEFAULT; }

// ===========================================================================
// Verbindung mit dem eingestellten Netz
// ===========================================================================
static bool staConnected() {
  return staActive && WiFi.status() == WL_CONNECTED && WiFi.localIP().isSet();
}

static void mdnsStart() {
  if (mdnsActive) return;
  mdnsActive = MDNS.begin(name());
  if (mdnsActive) MDNS.addService("http", "tcp", 80);
}

static void mdnsStop() {
  if (mdnsActive) { MDNS.end(); mdnsActive = false; }
}

static void staDisconnect() {
  if (staActive) WiFi.disconnect();               // nur die Verbindung, ein offener Hotspot bleibt
  staActive = false;
  wifiConnected = false;
  mdnsStop();
}

// Ein Versuch: blockiert bis zu ATTEMPT_MS (+ laufende Anmeldung), daher nie während einer Fahrt
static void staConnect() {
  lastAttemptMs = millis();
  if (!credentials.ssid[0]) return;
  staDisconnect();
  // Mit offenem Hotspot muss der Modus AP_STA sein: im Modus AP würde begin() den Hotspot unter dem
  // Namen des Heimnetzes neu starten (ESP8266-Kompatibilität in arduino-pico).
  WiFi.mode(hotspotOn ? WIFI_AP_STA : WIFI_STA);
  WiFi.setHostname(name());
  WiFi.setTimeout(ATTEMPT_MS);
  attempts++;
  msg.printf("# WLAN: verbinde mit '%s' ...\n", credentials.ssid);
  watchdogHold();                              // volle Watchdog-Zeit für den blockierenden Aufruf
  WiFi.beginNoBlock(credentials.ssid, credentials.password[0] ? credentials.password : nullptr);
  staActive = true;
  switch (cyw43_wifi_link_status(&cyw43_state, CYW43_ITF_STA)) {
    case CYW43_LINK_NONET:   error = 1; break;
    case CYW43_LINK_BADAUTH: error = 2; break;
    case CYW43_LINK_FAIL:    error = 3; break;
    default:                 error = 0; break;
  }
  if (error) msg.printf("# WLAN: '%s' %s.\n", credentials.ssid,
                          error == 1 ? "nicht gefunden" : error == 2 ? "- Passwort falsch" : "- Verbindung fehlgeschlagen");
  watchdogHold();
  sampleTimeoutRestart();                         // Messwerte wurden in der Zeit nicht abgeholt
  lastAttemptMs = millis();
}

// ===========================================================================
// Einrichtungs-Hotspot
// ===========================================================================
// manual: Tasten, Befehl oder Knopf - bleibt offen, auch wenn das eingestellte Netz erreichbar ist
// (schließt erst nach neuen Zugangsdaten bzw. nach MANUAL_IDLE_MS ohne Gäste)
static void hotspotStart(bool manual) {
  if (hotspotOn) {
    if (manual) { hotspotKeep = true; hotspotOffMs = 0; }
    return;
  }
  hotspotKeep = manual;
  hotspotGuestMs = millis();
  uint8_t mac[6];
  WiFi.macAddress(mac);
  snprintf(hotspotSsid, sizeof(hotspotSsid), "OpenSmartPress-%02X%02X", mac[4], mac[5]);
  if (staActive) WiFi.mode(WIFI_AP_STA);
  if (WiFi.beginAP(hotspotSsid) != WL_CONNECTED) {   // ohne Passwort: offen
    msg.println(F("# WLAN: Einrichtungs-Hotspot konnte nicht gestartet werden."));
    return;
  }
  hotspotOn = true;
  hotspotOffMs = 0;
  dns = new DNSServer();
  dns->start(53, "*", WiFi.softAPIP());          // jeder Name -> eigene Adresse (Anmeldeseite)
  msg.printf("# WLAN-Einrichtung: offenes WLAN '%s' - verbinden, dann oeffnet sich die Seite\n"
              "#   (sonst http://%s/wlan aufrufen). Nur die WLAN-Seite ist darueber erreichbar.\n",
              hotspotSsid, WiFi.softAPIP().toString().c_str());
}

static void hotspotStop() {
  if (!hotspotOn) return;
  if (dns) { dns->stop(); delete dns; dns = nullptr; }
  WiFi.disconnectAP();
  hotspotOn = false;
  hotspotOffMs = 0;
  msg.println(F("# WLAN-Einrichtung: Hotspot geschlossen."));
}

// ===========================================================================
// Ablauf
// ===========================================================================
static void credentialsDefault() {
  memset(&credentials, 0, sizeof(credentials));
#if WIFI_PRESET
  strncpy(credentials.ssid, WLAN_SSID, WIFI_SSID_MAX);
  strncpy(credentials.password, WLAN_PASSWORT, WIFI_PASSWORD_MAX);
  strncpy(credentials.name, WLAN_HOSTNAME, WIFI_NAME_MAX);
#endif
}

void wifiStart(bool configure) {
  if (!loadWifiCredentials(credentials)) credentialsDefault();
  credentialsSinceMs = millis();
  if (credentials.ssid[0]) {
    WiFi.setHostname(name());
    staConnect();
  } else {
    msg.println(F("# WLAN: keine Zugangsdaten gespeichert."));
  }
  if (configure) msg.println(F("# START und STOPP beim Einschalten gedrueckt -> WLAN-Einrichtung."));
  if (configure || !credentials.ssid[0]) hotspotStart(configure);
}

static void verify() {
  const uint32_t now = millis();
  const bool connected = staConnected();
  if (connected && !wifiConnected) {
    wifiConnected = true;
    connectedSinceSetup = true;
    error = 0;
    mdnsStart();
    msg.printf("# WLAN verbunden: http://%s  bzw. http://%s.local  (RSSI %ld dBm)\n",
                WiFi.localIP().toString().c_str(), name(), (long)WiFi.RSSI());
    if (hotspotOn && !hotspotKeep) {
      hotspotOffMs = now + LINGER_MS;
      if (hotspotOffMs == 0) hotspotOffMs = 1;
      msg.printf("# WLAN-Einrichtung: Hotspot schliesst in %lu s.\n", (unsigned long)(LINGER_MS / 1000));
    }
  } else if (!connected && wifiConnected) {
    wifiConnected = false;
    hotspotOffMs = 0;                            // Hotspot bleibt offen, bis die Verbindung wieder steht
    msg.println(F("# WLAN getrennt - verbinde neu ..."));
    lastAttemptMs = now;
  }

  if (hotspotOn && hotspotOffMs && (int32_t)(now - hotspotOffMs) >= 0) hotspotStop();

  // Von Hand geöffnet und vergessen: verbunden und MANUAL_IDLE_MS lang kein Gerät im Hotspot -> zu
  if (hotspotOn && hotspotKeep && now - guestCheckMs >= 5000) {
    guestCheckMs = now;
    if (!connected || WiFi.softAPgetStationNum() > 0) hotspotGuestMs = now;
    else if (now - hotspotGuestMs > MANUAL_IDLE_MS) hotspotStop();
  }

  // Netz seit dem Einschalten (bzw. seit neuen Zugangsdaten) nie erreicht -> Hotspot, einmal
  if (!hotspotOn && !fallbackDone && !connectedSinceSetup && now - credentialsSinceMs > FALLBACK_MS) {
    fallbackDone = true;
    msg.printf("# WLAN: '%s' seit %lu s nicht erreichbar -> Einrichtungs-Hotspot.\n",
                credentials.ssid, (unsigned long)(FALLBACK_MS / 1000));
    hotspotStart(false);
  }

  // Neu verbinden: nie während einer Fahrt, bei offenem Hotspot seltener und nur ohne Gäste
  if (!connected && credentials.ssid[0] && !drive::busy() &&
      now - lastAttemptMs > (hotspotOn ? RETRY_HS_MS : RETRY_MS) &&
      (!hotspotOn || WiFi.softAPgetStationNum() == 0)) {
    staConnect();
  }
}

void wifiStep() {
  if (offDue) {
    offDue = false;
    wifiOn = false;
    hotspotStop();
    staDisconnect();
    WiFi.end();
    msg.println(F("# WLAN aus. Wieder einschalten mit 'wlan an' (nur ueber USB moeglich)."));
  }
  if (!wifiOn) return;
  if (dns) dns->processNextRequest();
  if (closeDue) { closeDue = false; hotspotStop(); }
  if (hotspotDue)    { hotspotDue = false; hotspotStart(true); }
  if (retryDue && !drive::busy()) {
    retryDue = false;
    if (credentials.ssid[0]) staConnect(); else staDisconnect();
  }
  if (millis() - lastCheckMs >= 500) {
    lastCheckMs = millis();
    verify();
  }
}

void wifiTurnOff() {
  if (wifiOn) offDue = true;
}

void wifiTurnOn() {
  if (wifiOn) return;
  wifiOn = true;
  credentialsSinceMs = millis();
  connectedSinceSetup = false;
  fallbackDone = false;
  if (credentials.ssid[0]) staConnect(); else hotspotStart(false);
}

void wifiHotspotOpen()    { hotspotDue = true; }
void wifiHotspotClose() { closeDue = true; }

bool wifiHotspotRequest(const IPAddress &local) {
  return hotspotOn && local == WiFi.softAPIP();
}

// ===========================================================================
// Zugangsdaten ändern
// ===========================================================================
static bool printable(const char *s) {               // WPA2-Passwort: ASCII 32..126
  for (; *s; s++) if ((uint8_t)*s < 0x20 || (uint8_t)*s > 0x7E) return false;
  return true;
}

static bool stripControlChars(const char *s) {      // SSID: beliebige Bytes außer Steuerzeichen (UTF-8 erlaubt)
  for (; *s; s++) if ((uint8_t)*s < 0x20 || (uint8_t)*s == 0x7F) return false;
  return true;
}

const char *setWifiCredentials(const char *ssid, const char *password, const char *newName) {
  if (!ssid || !ssid[0] || strlen(ssid) > WIFI_SSID_MAX) return "SSID fehlt oder ist laenger als 32 Zeichen";
  if (!stripControlChars(ssid)) return "SSID mit Steuerzeichen wird nicht unterstuetzt";
  WifiCredentials z = credentials;
  const bool sameNetwork = strcmp(ssid, credentials.ssid) == 0;
  memset(z.ssid, 0, sizeof(z.ssid));
  strncpy(z.ssid, ssid, WIFI_SSID_MAX);
  if (password) {
    const size_t n = strlen(password);
    if ((n != 0 && n < 8) || n > WIFI_PASSWORD_MAX || !printable(password))
      return "Passwort: 8 bis 63 Zeichen (leer = offenes Netz)";
    memset(z.password, 0, sizeof(z.password));
    strncpy(z.password, password, WIFI_PASSWORD_MAX);
  } else if (!sameNetwork) {
    memset(z.password, 0, sizeof(z.password));   // anderes Netz ohne Passwort = offenes Netz
  }
  if (newName) {
    char n[WIFI_NAME_MAX + 1] = "";
    size_t l = strlen(newName);
    if (l > WIFI_NAME_MAX) return "Geraetename: hoechstens 22 Zeichen";
    for (size_t i = 0; i < l; i++) {
      const char c = (char)tolower((unsigned char)newName[i]);
      if (!isalnum((unsigned char)c) && c != '-') return "Geraetename: nur a-z, 0-9 und '-'";
      n[i] = c;
    }
    n[l] = '\0';
    if (l && (n[0] == '-' || n[l - 1] == '-')) return "Geraetename: nicht mit '-' beginnen oder enden";
    memset(z.name, 0, sizeof(z.name));
    strncpy(z.name, n, WIFI_NAME_MAX);
  }
  if (drive::busy()) return "Antrieb faehrt - erst im Stillstand speichern";
  if (!saveWifiCredentials(z)) return "Speichern fehlgeschlagen (Dateisystem)";
  credentials = z;
  draftActive = false;
  credentialsSinceMs = millis();
  connectedSinceSetup = false;
  fallbackDone = false;
  attempts = 0;
  error = 0;
  hotspotKeep = false;                         // klappt die neue Verbindung, schließt der Hotspot nach 60 s
  retryDue = true;
  msg.printf("# WLAN: Zugangsdaten fuer '%s' gespeichert, Geraetename '%s'.\n", credentials.ssid, name());
  return nullptr;
}

bool wifiForget() {
  if (!deleteWifiCredentials()) return false;
  memset(&credentials, 0, sizeof(credentials));
  draftActive = false;
  attempts = 0;
  error = 0;
  retryDue = true;                             // trennt die Verbindung
  hotspotDue = true;
  msg.println(F("# WLAN: Zugangsdaten geloescht."));
  return true;
}

bool wifiScanStart() {
  if (drive::busy()) return false;
  WiFi.scanNetworks(true);                       // im Hintergrund, Ergebnis über wifiScanResult()
  return true;
}

int wifiScanResult() {
  return WiFi.scanComplete();
}

// ===========================================================================
// Status, Befehle
// ===========================================================================
WifiState wifiStatus() {
  WifiState s;
  s.hotspot     = hotspotOn;
  s.connected   = wifiOn && staConnected();
  s.credentials      = credentials.ssid[0] != '\0';
  s.ssid        = credentials.ssid;
  s.name        = name();
  s.hotspotSsid = hotspotSsid;
  s.ip          = s.connected ? WiFi.localIP() : IPAddress();
  s.hotspotIp   = hotspotOn ? WiFi.softAPIP() : IPAddress();
  s.rssi        = wifiRssi();
  s.attempts    = attempts;
  s.error      = error;
  s.hotspotOffS = 0;
  if (hotspotOn && hotspotOffMs) {
    const int32_t remaining = (int32_t)(hotspotOffMs - millis());
    s.hotspotOffS = remaining > 0 ? (uint8_t)((remaining + 999) / 1000) : 1;
  }
  return s;
}

void wifiInfo() {
  msg.printf("# WLAN: %s, Netz '%s', Name %s", wifiOn ? "an" : "AUS", credentials.ssid[0] ? credentials.ssid : "-", name());
  if (wifiOn && staConnected()) {
    msg.printf(", verbunden: http://%s (http://%s.local), RSSI %ld dBm\n",
                WiFi.localIP().toString().c_str(), name(), (long)WiFi.RSSI());
  } else {
    msg.println(wifiOn ? F(", nicht verbunden") : F(""));
  }
  if (hotspotOn) {
    msg.printf("#       Einrichtungs-Hotspot '%s' offen: http://%s/wlan\n", hotspotSsid,
                WiFi.softAPIP().toString().c_str());
  }
  if (draftActive) {
    msg.printf("#       Entwurf (mit 'wlan ok' uebernehmen): Netz '%s', Passwort %s, Name '%s'\n",
                draft.ssid, draft.password[0] ? "gesetzt" : "leer (offenes Netz)",
                draft.name[0] ? draft.name : NAME_DEFAULT);
  }
}

long wifiRssi() {
  return (wifiOn && staConnected()) ? (long)WiFi.RSSI() : 0L;
}

// Rest der Zeile nach dem ersten Wort (führende Leerzeichen weg, Groß-/Kleinschreibung bleibt)
static char *nextWord(char *s, char **remaining) {
  while (*s == ' ' || *s == '\t') s++;
  char *e = s;
  while (*e && *e != ' ' && *e != '\t') e++;
  if (*e) { *e = '\0'; e++; }
  while (*e == ' ' || *e == '\t') e++;
  *remaining = e;
  return s;
}

void wifiCommand(char *text) {
  char *remaining;
  const char *w = nextWord(text, &remaining);
  if (strcasecmp(w, "aus") == 0) {
    wifiTurnOff();               // nicht sofort: der Befehl kann aus einem laufenden HTTP-Aufruf kommen
  } else if (strcasecmp(w, "an") == 0) {
    wifiTurnOn();
  } else if (strcasecmp(w, "hotspot") == 0) {
    if (!wifiOn) { msg.println(F("# WLAN ist aus ('wlan an').")); return; }
    if (strcasecmp(remaining, "aus") == 0) wifiHotspotClose(); else wifiHotspotOpen();
  } else if (strcasecmp(w, "netz") == 0 || strcasecmp(w, "pw") == 0 || strcasecmp(w, "name") == 0) {
    if (!draftActive) { draft = credentials; draftActive = true; }
    if (strcasecmp(w, "netz") == 0) {
      if (!remaining[0] || strlen(remaining) > WIFI_SSID_MAX) { msg.println(F("# Aufruf: wlan netz <SSID> (1..32 Zeichen)")); return; }
      memset(draft.ssid, 0, sizeof(draft.ssid));
      strncpy(draft.ssid, remaining, WIFI_SSID_MAX);
      memset(draft.password, 0, sizeof(draft.password));   // neues Netz: Passwort neu eingeben
    } else if (strcasecmp(w, "pw") == 0) {
      if (strlen(remaining) > WIFI_PASSWORD_MAX) { msg.println(F("# Passwort: hoechstens 63 Zeichen")); return; }
      memset(draft.password, 0, sizeof(draft.password));
      strncpy(draft.password, remaining, WIFI_PASSWORD_MAX);
    } else {
      memset(draft.name, 0, sizeof(draft.name));
      strncpy(draft.name, remaining, WIFI_NAME_MAX);
    }
    msg.printf("# WLAN-Entwurf: Netz '%s', Passwort %s, Name '%s' - mit 'wlan ok' speichern und verbinden.\n",
                draft.ssid, draft.password[0] ? "gesetzt" : "leer (offenes Netz)",
                draft.name[0] ? draft.name : NAME_DEFAULT);
  } else if (strcasecmp(w, "ok") == 0) {
    if (!draftActive) { msg.println(F("# Kein Entwurf - erst 'wlan netz <SSID>' und 'wlan pw <Passwort>'.")); return; }
    const char *f = setWifiCredentials(draft.ssid, draft.password, draft.name);
    if (f) msg.printf("# WLAN: %s.\n", f);
  } else if (strcasecmp(w, "vergessen") == 0) {
    if (strcasecmp(remaining, "ja") != 0) { msg.println(F("# Zugangsdaten wirklich loeschen? 'wlan vergessen ja'")); return; }
    if (!wifiForget()) msg.println(F("# Antrieb faehrt - erst im Stillstand."));
  } else {
    wifiInfo();
  }
}
