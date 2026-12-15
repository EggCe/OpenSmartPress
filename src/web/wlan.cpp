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
#define WLAN_VORGABE 1
#else
#define WLAN_VORGABE 0
#endif

static const char NAME_STANDARD[] = "opensmartpress";

static constexpr uint32_t VERSUCH_MS        = 3000;    // WiFi-Timeout eines Versuchs (blockiert Kern 0)
static constexpr uint32_t WIEDERHOLEN_MS    = 20000;   // neuer Versuch ohne Hotspot
static constexpr uint32_t WIEDERHOLEN_HS_MS = 60000;   // neuer Versuch bei offenem Hotspot (ohne Gäste)
static constexpr uint32_t RUECKFALL_MS      = 120000;  // so lange nie verbunden -> Hotspot
static constexpr uint32_t NACHLAUF_MS       = 60000;   // Hotspot nach erfolgreicher Verbindung noch offen
static constexpr uint32_t VON_HAND_LEER_MS  = 600000;  // von Hand geöffnet, verbunden, ohne Gäste -> zu

bool               wlanAn = true;
static WlanZugang  zugang;                     // aktive Zugangsdaten (Name leer = NAME_STANDARD)
static WlanZugang  entwurf;                    // Befehle 'wlan netz/pw/name', übernommen mit 'wlan ok'
static bool        entwurfAktiv = false;
static bool        wlanVerbunden = false;
static bool        mdnsAktiv = false;
static bool        staAktiv = false;           // Verbindung mit dem eingestellten Netz gestartet
static bool        hotspotAn = false;
static DNSServer  *dns = nullptr;              // nur bei offenem Hotspot (Heap)
static char        hotspotSsid[24] = "";
static bool        seitZugangVerbunden = false;   // seit dem Start bzw. dem Ändern der Zugangsdaten
static bool        rueckfallErledigt = false;     // automatischer Hotspot höchstens einmal je Zugangsdaten
static uint32_t    zugangSeitMs = 0;
static uint32_t    letzterVersuchMs = 0;
static uint32_t    hotspotAusMs = 0;           // != 0: Hotspot zu diesem Zeitpunkt schließen
static bool        hotspotHalten = false;      // von Hand geöffnet: schließt nicht schon beim Verbinden
static uint32_t    hotspotGastMs = 0;          // zuletzt ein Gerät im Hotspot (bzw. noch nicht verbunden)
static uint32_t    gastPruefungMs = 0;
static uint16_t    versuche = 0;
static uint8_t     fehler = 0;
static uint32_t    letztePruefungMs = 0;
// Aufträge für den nächsten wlanSchritt() (Befehle können aus einer HTTP-Anfrage kommen)
static bool        ausFaellig = false, hotspotFaellig = false, schliessenFaellig = false, neuFaellig = false;

static const char *name() { return zugang.name[0] ? zugang.name : NAME_STANDARD; }

// ===========================================================================
// Verbindung mit dem eingestellten Netz
// ===========================================================================
static bool staVerbunden() {
  return staAktiv && WiFi.status() == WL_CONNECTED && WiFi.localIP().isSet();
}

static void mdnsStarten() {
  if (mdnsAktiv) return;
  mdnsAktiv = MDNS.begin(name());
  if (mdnsAktiv) MDNS.addService("http", "tcp", 80);
}

static void mdnsBeenden() {
  if (mdnsAktiv) { MDNS.end(); mdnsAktiv = false; }
}

static void staTrennen() {
  if (staAktiv) WiFi.disconnect();               // nur die Verbindung, ein offener Hotspot bleibt
  staAktiv = false;
  wlanVerbunden = false;
  mdnsBeenden();
}

// Ein Versuch: blockiert bis zu VERSUCH_MS (+ laufende Anmeldung), daher nie während einer Fahrt
static void staVerbinden() {
  letzterVersuchMs = millis();
  if (!zugang.ssid[0]) return;
  staTrennen();
  // Mit offenem Hotspot muss der Modus AP_STA sein: im Modus AP würde begin() den Hotspot unter dem
  // Namen des Heimnetzes neu starten (ESP8266-Kompatibilität in arduino-pico).
  WiFi.mode(hotspotAn ? WIFI_AP_STA : WIFI_STA);
  WiFi.setHostname(name());
  WiFi.setTimeout(VERSUCH_MS);
  versuche++;
  meld.printf("# WLAN: verbinde mit '%s' ...\n", zugang.ssid);
  watchdogWarten();                              // volle Watchdog-Zeit für den blockierenden Aufruf
  WiFi.beginNoBlock(zugang.ssid, zugang.passwort[0] ? zugang.passwort : nullptr);
  staAktiv = true;
  switch (cyw43_wifi_link_status(&cyw43_state, CYW43_ITF_STA)) {
    case CYW43_LINK_NONET:   fehler = 1; break;
    case CYW43_LINK_BADAUTH: fehler = 2; break;
    case CYW43_LINK_FAIL:    fehler = 3; break;
    default:                 fehler = 0; break;
  }
  if (fehler) meld.printf("# WLAN: '%s' %s.\n", zugang.ssid,
                          fehler == 1 ? "nicht gefunden" : fehler == 2 ? "- Passwort falsch" : "- Verbindung fehlgeschlagen");
  watchdogWarten();
  messTimeoutNeustart();                         // Messwerte wurden in der Zeit nicht abgeholt
  letzterVersuchMs = millis();
}

// ===========================================================================
// Einrichtungs-Hotspot
// ===========================================================================
// vonHand: Tasten, Befehl oder Knopf - bleibt offen, auch wenn das eingestellte Netz erreichbar ist
// (schließt erst nach neuen Zugangsdaten bzw. nach VON_HAND_LEER_MS ohne Gäste)
static void hotspotStarten(bool vonHand) {
  if (hotspotAn) {
    if (vonHand) { hotspotHalten = true; hotspotAusMs = 0; }
    return;
  }
  hotspotHalten = vonHand;
  hotspotGastMs = millis();
  uint8_t mac[6];
  WiFi.macAddress(mac);
  snprintf(hotspotSsid, sizeof(hotspotSsid), "OpenSmartPress-%02X%02X", mac[4], mac[5]);
  if (staAktiv) WiFi.mode(WIFI_AP_STA);
  if (WiFi.beginAP(hotspotSsid) != WL_CONNECTED) {   // ohne Passwort: offen
    meld.println(F("# WLAN: Einrichtungs-Hotspot konnte nicht gestartet werden."));
    return;
  }
  hotspotAn = true;
  hotspotAusMs = 0;
  dns = new DNSServer();
  dns->start(53, "*", WiFi.softAPIP());          // jeder Name -> eigene Adresse (Anmeldeseite)
  meld.printf("# WLAN-Einrichtung: offenes WLAN '%s' - verbinden, dann oeffnet sich die Seite\n"
              "#   (sonst http://%s/wlan aufrufen). Nur die WLAN-Seite ist darueber erreichbar.\n",
              hotspotSsid, WiFi.softAPIP().toString().c_str());
}

static void hotspotBeenden() {
  if (!hotspotAn) return;
  if (dns) { dns->stop(); delete dns; dns = nullptr; }
  WiFi.disconnectAP();
  hotspotAn = false;
  hotspotAusMs = 0;
  meld.println(F("# WLAN-Einrichtung: Hotspot geschlossen."));
}

// ===========================================================================
// Ablauf
// ===========================================================================
static void zugangStandard() {
  memset(&zugang, 0, sizeof(zugang));
#if WLAN_VORGABE
  strncpy(zugang.ssid, WLAN_SSID, WLAN_SSID_MAX);
  strncpy(zugang.passwort, WLAN_PASSWORT, WLAN_PASSWORT_MAX);
  strncpy(zugang.name, WLAN_HOSTNAME, WLAN_NAME_MAX);
#endif
}

void wlanStarten(bool einrichten) {
  if (!wlanZugangLaden(zugang)) zugangStandard();
  zugangSeitMs = millis();
  if (zugang.ssid[0]) {
    WiFi.setHostname(name());
    staVerbinden();
  } else {
    meld.println(F("# WLAN: keine Zugangsdaten gespeichert."));
  }
  if (einrichten) meld.println(F("# START und STOPP beim Einschalten gedrueckt -> WLAN-Einrichtung."));
  if (einrichten || !zugang.ssid[0]) hotspotStarten(einrichten);
}

static void pruefen() {
  const uint32_t jetzt = millis();
  const bool verbunden = staVerbunden();
  if (verbunden && !wlanVerbunden) {
    wlanVerbunden = true;
    seitZugangVerbunden = true;
    fehler = 0;
    mdnsStarten();
    meld.printf("# WLAN verbunden: http://%s  bzw. http://%s.local  (RSSI %ld dBm)\n",
                WiFi.localIP().toString().c_str(), name(), (long)WiFi.RSSI());
    if (hotspotAn && !hotspotHalten) {
      hotspotAusMs = jetzt + NACHLAUF_MS;
      if (hotspotAusMs == 0) hotspotAusMs = 1;
      meld.printf("# WLAN-Einrichtung: Hotspot schliesst in %lu s.\n", (unsigned long)(NACHLAUF_MS / 1000));
    }
  } else if (!verbunden && wlanVerbunden) {
    wlanVerbunden = false;
    hotspotAusMs = 0;                            // Hotspot bleibt offen, bis die Verbindung wieder steht
    meld.println(F("# WLAN getrennt - verbinde neu ..."));
    letzterVersuchMs = jetzt;
  }

  if (hotspotAn && hotspotAusMs && (int32_t)(jetzt - hotspotAusMs) >= 0) hotspotBeenden();

  // Von Hand geöffnet und vergessen: verbunden und VON_HAND_LEER_MS lang kein Gerät im Hotspot -> zu
  if (hotspotAn && hotspotHalten && jetzt - gastPruefungMs >= 5000) {
    gastPruefungMs = jetzt;
    if (!verbunden || WiFi.softAPgetStationNum() > 0) hotspotGastMs = jetzt;
    else if (jetzt - hotspotGastMs > VON_HAND_LEER_MS) hotspotBeenden();
  }

  // Netz seit dem Einschalten (bzw. seit neuen Zugangsdaten) nie erreicht -> Hotspot, einmal
  if (!hotspotAn && !rueckfallErledigt && !seitZugangVerbunden && jetzt - zugangSeitMs > RUECKFALL_MS) {
    rueckfallErledigt = true;
    meld.printf("# WLAN: '%s' seit %lu s nicht erreichbar -> Einrichtungs-Hotspot.\n",
                zugang.ssid, (unsigned long)(RUECKFALL_MS / 1000));
    hotspotStarten(false);
  }

  // Neu verbinden: nie während einer Fahrt, bei offenem Hotspot seltener und nur ohne Gäste
  if (!verbunden && zugang.ssid[0] && !antrieb::beschaeftigt() &&
      jetzt - letzterVersuchMs > (hotspotAn ? WIEDERHOLEN_HS_MS : WIEDERHOLEN_MS) &&
      (!hotspotAn || WiFi.softAPgetStationNum() == 0)) {
    staVerbinden();
  }
}

void wlanSchritt() {
  if (ausFaellig) {
    ausFaellig = false;
    wlanAn = false;
    hotspotBeenden();
    staTrennen();
    WiFi.end();
    meld.println(F("# WLAN aus. Wieder einschalten mit 'wlan an' (nur ueber USB moeglich)."));
  }
  if (!wlanAn) return;
  if (dns) dns->processNextRequest();
  if (schliessenFaellig) { schliessenFaellig = false; hotspotBeenden(); }
  if (hotspotFaellig)    { hotspotFaellig = false; hotspotStarten(true); }
  if (neuFaellig && !antrieb::beschaeftigt()) {
    neuFaellig = false;
    if (zugang.ssid[0]) staVerbinden(); else staTrennen();
  }
  if (millis() - letztePruefungMs >= 500) {
    letztePruefungMs = millis();
    pruefen();
  }
}

void wlanAusschalten() {
  if (wlanAn) ausFaellig = true;
}

void wlanEinschalten() {
  if (wlanAn) return;
  wlanAn = true;
  zugangSeitMs = millis();
  seitZugangVerbunden = false;
  rueckfallErledigt = false;
  if (zugang.ssid[0]) staVerbinden(); else hotspotStarten(false);
}

void wlanHotspotOeffnen()    { hotspotFaellig = true; }
void wlanHotspotSchliessen() { schliessenFaellig = true; }

bool wlanHotspotAnfrage(const IPAddress &lokal) {
  return hotspotAn && lokal == WiFi.softAPIP();
}

// ===========================================================================
// Zugangsdaten ändern
// ===========================================================================
static bool druckbar(const char *s) {               // WPA2-Passwort: ASCII 32..126
  for (; *s; s++) if ((uint8_t)*s < 0x20 || (uint8_t)*s > 0x7E) return false;
  return true;
}

static bool ohneSteuerzeichen(const char *s) {      // SSID: beliebige Bytes außer Steuerzeichen (UTF-8 erlaubt)
  for (; *s; s++) if ((uint8_t)*s < 0x20 || (uint8_t)*s == 0x7F) return false;
  return true;
}

const char *wlanZugangSetzen(const char *ssid, const char *passwort, const char *neuName) {
  if (!ssid || !ssid[0] || strlen(ssid) > WLAN_SSID_MAX) return "SSID fehlt oder ist laenger als 32 Zeichen";
  if (!ohneSteuerzeichen(ssid)) return "SSID mit Steuerzeichen wird nicht unterstuetzt";
  WlanZugang z = zugang;
  const bool gleichesNetz = strcmp(ssid, zugang.ssid) == 0;
  memset(z.ssid, 0, sizeof(z.ssid));
  strncpy(z.ssid, ssid, WLAN_SSID_MAX);
  if (passwort) {
    const size_t n = strlen(passwort);
    if ((n != 0 && n < 8) || n > WLAN_PASSWORT_MAX || !druckbar(passwort))
      return "Passwort: 8 bis 63 Zeichen (leer = offenes Netz)";
    memset(z.passwort, 0, sizeof(z.passwort));
    strncpy(z.passwort, passwort, WLAN_PASSWORT_MAX);
  } else if (!gleichesNetz) {
    memset(z.passwort, 0, sizeof(z.passwort));   // anderes Netz ohne Passwort = offenes Netz
  }
  if (neuName) {
    char n[WLAN_NAME_MAX + 1] = "";
    size_t l = strlen(neuName);
    if (l > WLAN_NAME_MAX) return "Geraetename: hoechstens 22 Zeichen";
    for (size_t i = 0; i < l; i++) {
      const char c = (char)tolower((unsigned char)neuName[i]);
      if (!isalnum((unsigned char)c) && c != '-') return "Geraetename: nur a-z, 0-9 und '-'";
      n[i] = c;
    }
    n[l] = '\0';
    if (l && (n[0] == '-' || n[l - 1] == '-')) return "Geraetename: nicht mit '-' beginnen oder enden";
    memset(z.name, 0, sizeof(z.name));
    strncpy(z.name, n, WLAN_NAME_MAX);
  }
  if (antrieb::beschaeftigt()) return "Antrieb faehrt - erst im Stillstand speichern";
  if (!wlanZugangSpeichern(z)) return "Speichern fehlgeschlagen (Dateisystem)";
  zugang = z;
  entwurfAktiv = false;
  zugangSeitMs = millis();
  seitZugangVerbunden = false;
  rueckfallErledigt = false;
  versuche = 0;
  fehler = 0;
  hotspotHalten = false;                         // klappt die neue Verbindung, schließt der Hotspot nach 60 s
  neuFaellig = true;
  meld.printf("# WLAN: Zugangsdaten fuer '%s' gespeichert, Geraetename '%s'.\n", zugang.ssid, name());
  return nullptr;
}

bool wlanVergessen() {
  if (!wlanZugangLoeschen()) return false;
  memset(&zugang, 0, sizeof(zugang));
  entwurfAktiv = false;
  versuche = 0;
  fehler = 0;
  neuFaellig = true;                             // trennt die Verbindung
  hotspotFaellig = true;
  meld.println(F("# WLAN: Zugangsdaten geloescht."));
  return true;
}

bool wlanSucheStarten() {
  if (antrieb::beschaeftigt()) return false;
  WiFi.scanNetworks(true);                       // im Hintergrund, Ergebnis über wlanSucheErgebnis()
  return true;
}

int wlanSucheErgebnis() {
  return WiFi.scanComplete();
}

// ===========================================================================
// Status, Befehle
// ===========================================================================
WlanStatus wlanStatus() {
  WlanStatus s;
  s.hotspot     = hotspotAn;
  s.verbunden   = wlanAn && staVerbunden();
  s.zugang      = zugang.ssid[0] != '\0';
  s.ssid        = zugang.ssid;
  s.name        = name();
  s.hotspotSsid = hotspotSsid;
  s.ip          = s.verbunden ? WiFi.localIP() : IPAddress();
  s.hotspotIp   = hotspotAn ? WiFi.softAPIP() : IPAddress();
  s.rssi        = wlanRssi();
  s.versuche    = versuche;
  s.fehler      = fehler;
  s.hotspotAusS = 0;
  if (hotspotAn && hotspotAusMs) {
    const int32_t rest = (int32_t)(hotspotAusMs - millis());
    s.hotspotAusS = rest > 0 ? (uint8_t)((rest + 999) / 1000) : 1;
  }
  return s;
}

void wlanInfo() {
  meld.printf("# WLAN: %s, Netz '%s', Name %s", wlanAn ? "an" : "AUS", zugang.ssid[0] ? zugang.ssid : "-", name());
  if (wlanAn && staVerbunden()) {
    meld.printf(", verbunden: http://%s (http://%s.local), RSSI %ld dBm\n",
                WiFi.localIP().toString().c_str(), name(), (long)WiFi.RSSI());
  } else {
    meld.println(wlanAn ? F(", nicht verbunden") : F(""));
  }
  if (hotspotAn) {
    meld.printf("#       Einrichtungs-Hotspot '%s' offen: http://%s/wlan\n", hotspotSsid,
                WiFi.softAPIP().toString().c_str());
  }
  if (entwurfAktiv) {
    meld.printf("#       Entwurf (mit 'wlan ok' uebernehmen): Netz '%s', Passwort %s, Name '%s'\n",
                entwurf.ssid, entwurf.passwort[0] ? "gesetzt" : "leer (offenes Netz)",
                entwurf.name[0] ? entwurf.name : NAME_STANDARD);
  }
}

long wlanRssi() {
  return (wlanAn && staVerbunden()) ? (long)WiFi.RSSI() : 0L;
}

// Rest der Zeile nach dem ersten Wort (führende Leerzeichen weg, Groß-/Kleinschreibung bleibt)
static char *naechstesWort(char *s, char **rest) {
  while (*s == ' ' || *s == '\t') s++;
  char *e = s;
  while (*e && *e != ' ' && *e != '\t') e++;
  if (*e) { *e = '\0'; e++; }
  while (*e == ' ' || *e == '\t') e++;
  *rest = e;
  return s;
}

void wlanBefehl(char *text) {
  char *rest;
  const char *w = naechstesWort(text, &rest);
  if (strcasecmp(w, "aus") == 0) {
    wlanAusschalten();               // nicht sofort: der Befehl kann aus einem laufenden HTTP-Aufruf kommen
  } else if (strcasecmp(w, "an") == 0) {
    wlanEinschalten();
  } else if (strcasecmp(w, "hotspot") == 0) {
    if (!wlanAn) { meld.println(F("# WLAN ist aus ('wlan an').")); return; }
    if (strcasecmp(rest, "aus") == 0) wlanHotspotSchliessen(); else wlanHotspotOeffnen();
  } else if (strcasecmp(w, "netz") == 0 || strcasecmp(w, "pw") == 0 || strcasecmp(w, "name") == 0) {
    if (!entwurfAktiv) { entwurf = zugang; entwurfAktiv = true; }
    if (strcasecmp(w, "netz") == 0) {
      if (!rest[0] || strlen(rest) > WLAN_SSID_MAX) { meld.println(F("# Aufruf: wlan netz <SSID> (1..32 Zeichen)")); return; }
      memset(entwurf.ssid, 0, sizeof(entwurf.ssid));
      strncpy(entwurf.ssid, rest, WLAN_SSID_MAX);
      memset(entwurf.passwort, 0, sizeof(entwurf.passwort));   // neues Netz: Passwort neu eingeben
    } else if (strcasecmp(w, "pw") == 0) {
      if (strlen(rest) > WLAN_PASSWORT_MAX) { meld.println(F("# Passwort: hoechstens 63 Zeichen")); return; }
      memset(entwurf.passwort, 0, sizeof(entwurf.passwort));
      strncpy(entwurf.passwort, rest, WLAN_PASSWORT_MAX);
    } else {
      memset(entwurf.name, 0, sizeof(entwurf.name));
      strncpy(entwurf.name, rest, WLAN_NAME_MAX);
    }
    meld.printf("# WLAN-Entwurf: Netz '%s', Passwort %s, Name '%s' - mit 'wlan ok' speichern und verbinden.\n",
                entwurf.ssid, entwurf.passwort[0] ? "gesetzt" : "leer (offenes Netz)",
                entwurf.name[0] ? entwurf.name : NAME_STANDARD);
  } else if (strcasecmp(w, "ok") == 0) {
    if (!entwurfAktiv) { meld.println(F("# Kein Entwurf - erst 'wlan netz <SSID>' und 'wlan pw <Passwort>'.")); return; }
    const char *f = wlanZugangSetzen(entwurf.ssid, entwurf.passwort, entwurf.name);
    if (f) meld.printf("# WLAN: %s.\n", f);
  } else if (strcasecmp(w, "vergessen") == 0) {
    if (strcasecmp(rest, "ja") != 0) { meld.println(F("# Zugangsdaten wirklich loeschen? 'wlan vergessen ja'")); return; }
    if (!wlanVergessen()) meld.println(F("# Antrieb faehrt - erst im Stillstand."));
  } else {
    wlanInfo();
  }
}
