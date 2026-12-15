/*
 * mcp_web.cpp - MCP-Schnittstelle (Model Context Protocol) für KI-Agenten (nur Kern 0)
 *
 *   POST /mcp   JSON-RPC 2.0 nach MCP "Streamable HTTP", zustandslos: jede Anfrage steht für sich, die Antwort
 *               ist immer application/json (kein SSE, keine Mcp-Session-Id). Benachrichtigungen (ohne id) -> 202.
 *   GET  /mcp   405 (kein Ereignisstrom vom Pico)
 *
 * Methoden: initialize, ping, tools/list, tools/call. Werkzeuge (alle NUR LESEND):
 *   geraet_status         Bereitschaft, Antrieb, Kraft, aktives Los, Speicher, WLAN
 *   geraet_konfiguration  technische Parameter: ADC, Waage, Antrieb, Hub-Kalibrierung, Pressvorgang, Simulation,
 *                         Datenblattwerte der Wägezelle
 *   messkette_diagnose    Rauschen (live, letzte Rauschanalyse, Rauschvergleich), Nullpunktverlauf/Drift in Ruhe
 *                         (nullpunkt.h), Steifigkeit aus der Hub-Kalibrierung, verlorene Messwerte, Sensorwächter
 *   lose_auflisten        alle Lose (Sitzungen)
 *   los_uebersicht        Kennwerte je Pressung aus index.bin (seitenweise) + zusatz.json der Pressseite
 *   pressung_kurve        Kraft über Weg einer Pressung, auf max_punkte zusammengefasst
 *
 * Ergebnis eines Werkzeugs: ein Textinhalt, der selbst JSON ist (jsonMaskierung() maskiert ihn beim Senden).
 *
 * Sicherheit: Es gibt kein Werkzeug, das etwas ändert, fährt oder speichert - deshalb braucht /mcp die Kopfzeile
 * X-Waegezelle (CSRF-Schutz der schreibenden Routen) nicht. Gegen DNS-Rebinding (eine fremde Webseite, deren Name
 * auf die IP des Pico umgebogen wird) verlangt die MCP-Spezifikation eine Origin-Prüfung: Browser senden Origin bei
 * jedem POST mit; erlaubt sind nur Ursprünge mit IP-Adresse, "localhost" oder *.local. Agenten außerhalb eines
 * Browsers senden kein Origin und sind immer erlaubt. Wie die ganze Weboberfläche: kein Passwort, nur fürs eigene
 * Netz gedacht.
 *
 * Datenblattwerte in geraet_konfiguration stammen aus docs/hardware.md - bei Änderungen dort mitziehen.
 */
#include <WebServer.h>
#include <LittleFS.h>
#include <math.h>
#include "webserver.h"
#include "livedaten.h"
#include "wlan.h"
#include "../konfig.h"
#include "../einstellungen.h"
#include "../adc.h"
#include "../filter.h"
#include "../auftraege.h"
#include "../motor.h"
#include "../presse.h"
#include "../sitzungen.h"
#include "../verarbeitung.h"
#include "../jsonlesen.h"
#include "../version.h"

static WebServer *srv = nullptr;

static const char *const PROTOKOLLE[] = {"2025-11-25", "2025-06-18", "2025-03-26", "2024-11-05"};
static const char PROTOKOLL_STANDARD[] = "2025-06-18";

static constexpr uint16_t LOS_MAX_STANDARD   = 100;
static constexpr uint16_t LOS_MAX_GRENZE     = 500;
static constexpr uint16_t KURVE_STANDARD     = 400;
// Steifigkeit aus der Hub-Kalibrierung erst ab so viel Weg und Kraft über dem Kontakt (sonst nur Messunsicherheit:
// 1 Schritt = 1,25 µm bei 800 Schritten/mm, Kontaktschwelle ~1 N, Hysterese der Zelle 0,3 % FS = 1,5 N)
static constexpr double   STEIF_WEG_MIN_MM   = 0.05;
static constexpr double   STEIF_KRAFT_MIN_N  = 20.0;

// ===========================================================================
// Texte für den Agenten (UTF-8; werden beim Senden maskiert)
// ===========================================================================
static const char ANLEITUNG[] =
    "Wägezelle mit Presse (Raspberry Pi Pico 2 W, ADS1256, 50-kg-Wägezelle, Schrittmotor). Jede Pressung "
    "(Wiederladen: Geschoss in die Hülse setzen) wird als Kraft-über-Weg-Kurve mit Kennwerten gespeichert. "
    "Begriffe: Los = Sitzung (Serie von Pressungen), Patrone = Pressung (nr ab 1; gelöschte Nummern fehlen), "
    "Matrize = Werkzeug, Halsdruck = mittlere Plateaukraft (fmittelN), Losbrechkraft = Einführspitze am Anfang. "
    "Einheiten: Kraft N, Weg mm relativ zum kalibrierten Werkzeug-Endpunkt (0, positiv = tiefer), Zeiten Unix-Sekunden "
    "bzw. ms. Alle Werkzeuge lesen nur; Pressen, Fahren und Einstellen geht ausschließlich über die Weboberfläche. "
    "Vorgehen: geraet_status, dann lose_auflisten, los_uebersicht (Kennwerte je Pressung, zusatz = Ladedaten, Hülse, "
    "v0/MV, CBTO aus der Pressseite) und pressung_kurve für einzelne Kurven. Messkette beurteilen: "
    "geraet_konfiguration (Parameter, Datenblatt) und messkette_diagnose (Rauschen, Nullpunktdrift, Steifigkeit). "
    "Während der Antrieb fährt, antworten los_uebersicht und pressung_kurve mit einem Fehler: einige Sekunden warten "
    "und erneut fragen. Absolute Kräfte sind laut Datenblatt nur auf etwa ±0,5 % der Nennlast (±2,5 N) genau, "
    "Unterschiede zwischen Pressungen deutlich feiner.";

// Werkzeugliste (tools/list), muss gültiges JSON sein
static const char WERKZEUGE[] = R"J({"tools":[
{"name":"geraet_status","title":"Gerätestatus",
"description":"Momentaufnahme: pressbereit (sonst Grund), Zustand des Antriebs, Position, aktuelle Kraft, Sensorwächter, Simulation, Einrichtung, Hub seit dem Einschalten kalibriert, aktives Los, Flash-Speicher, WLAN.",
"inputSchema":{"type":"object","properties":{},"additionalProperties":false},
"annotations":{"readOnlyHint":true,"openWorldHint":false}},
{"name":"geraet_konfiguration","title":"Technische Konfiguration",
"description":"Alle technischen Parameter: ADC (Takt, Datenrate, PGA, µV/Count), Waage (Tara, Kalibrierfaktor, Empfindlichkeit in mV/V, Auflösung N/Count, Glättung, Warn-/Alarmgrenze), Antrieb (Schritte/mm, Geschwindigkeiten, Kontaktschwelle, Maximalkraft), Hub-Kalibrierung, Pressvorgang (Anfahrt, Pressgeschwindigkeit, Haltezeit), Simulationsparameter und die Datenblattwerte der Wägezelle (Nichtlinearität, Hysterese, Kriechen, Temperaturkoeffizienten) zur Einordnung von Messwerten.",
"inputSchema":{"type":"object","properties":{},"additionalProperties":false},
"annotations":{"readOnlyHint":true,"openWorldHint":false}},
{"name":"messkette_diagnose","title":"Diagnose der Messkette",
"description":"Kennwerte zur Beurteilung der Messkette. rauschen_live: Statistik der letzten Sekunden bei voller Datenrate (nur aussagekräftig, wenn antrieb_ruhig_jetzt true und die Zelle unbelastet ist). rauschanalyse / rauschvergleich: Ergebnis der letzten Rauschanalyse bzw. des Vergleichs mehrerer Datenraten (seit dem Einschalten, sonst null). nullpunkt: Messwert in Ruhe zwischen den Pressungen, je 2 min ein Eintrag über bis zu 8 h (Mittel, Streuung, ausgewertete Ruhezeit) mit linearer Drift in N/h - zeigt Temperaturdrift und Kriechen nach Last (Gewichtsverschiebung). steifigkeit von Rahmen + Werkzeug ohne Patrone (N/mm, Nachgiebigkeit µm/N; ermittelt false mit grund, solange keine Messung vorliegt): Quelle ist bevorzugt die gespeicherte Steifigkeitsprüfung (pruefung: Gerade ab 20 % der Spitzenkraft, R², Linearität und Hysterese in % der Spitzenkraft, Nullpunktrückkehr, Kalibrierfaktor damals und jetzt, mit verlauf auch alle Messpunkte), sonst die Hub-Kalibrierung, wenn sie mindestens 0,05 mm und 20 N über den Kontakt fährt. datenfluss: verlorene Messwerte, Ringpuffer, Sensorwächter.",
"inputSchema":{"type":"object","properties":{"verlauf":{"type":"boolean","description":"Nullpunktverlauf (bis 240 Einträge) und Messpunkte der Steifigkeitsprüfung mitsenden. Standard true."}},"additionalProperties":false},
"annotations":{"readOnlyHint":true,"openWorldHint":false}},
{"name":"lose_auflisten","title":"Lose auflisten",
"description":"Alle Lose (Sitzungen) mit id, Name, Notiz, Anzahl gültiger Pressungen und Erstellzeit, dazu das aktive Los und die Speicherbelegung.",
"inputSchema":{"type":"object","properties":{},"additionalProperties":false},
"annotations":{"readOnlyHint":true,"openWorldHint":false}},
{"name":"los_uebersicht","title":"Kennwerte eines Loses",
"description":"Kennwerte je Pressung eines Loses, seitenweise (ab, max; naechste_nr für die nächste Seite, null = Ende). Felder je Pressung: nr, zeit_unix, status (OK / Abbruch / Kraft im Eilgang), endgrund, kontakt, simuliert, kontaktMm, endMm, tiefeMm (Presstiefe), fmaxN und fmaxMm (Höchstkraft und Weg dort), fendN (Kraft am Endpunkt), fhaltN (nach der Haltezeit), fmittelN / fsigmaN / fminN / fspanneN (ab Kontakt bis Endpunkt; fmittelN = Halsdruck), arbeitJ, presszeitS, zykluszeitS, proben, verloren, punkte, tara, faktor, sps, vPressMmS, anfahrtMm, haltMs. zusatz = Daten der Pressseite: lad (Ladedaten), sort (Sortierung: kw Kennwert, modus, soll, a/b Grenzen), nh (nächste Hülse), ve (Geschwindigkeitseinheit), p = je Pressnummer {h Hülse, v v0/MV, c CBTO, f Flyer, b Bemerkung}.",
"inputSchema":{"type":"object","properties":{"los":{"type":"integer","minimum":1,"description":"Los-id aus lose_auflisten; fehlt = aktives Los"},"ab":{"type":"integer","minimum":1,"description":"erste Pressnummer, Standard 1"},"max":{"type":"integer","minimum":1,"maximum":500,"description":"höchstens so viele Pressungen, Standard 100"},"zusatz":{"type":"boolean","description":"zusatz.json mitsenden, Standard true"}},"additionalProperties":false},
"annotations":{"readOnlyHint":true,"openWorldHint":false}},
{"name":"pressung_kurve","title":"Kraft-Weg-Kurve einer Pressung",
"description":"Kurve einer Pressung: Kennwerte (wie los_uebersicht) und Punkte [weg_mm, kraft_N, t_ms] (t ab Beginn des Pressens). Gespeichert sind bis 1984 Wegabschnitte; je gruppe aufeinanderfolgende werden gemittelt, damit höchstens max_punkte herauskommen. Höchstkraft exakt: fmaxN in den Kennwerten.",
"inputSchema":{"type":"object","properties":{"los":{"type":"integer","minimum":1,"description":"Los-id; fehlt = aktives Los"},"nr":{"type":"integer","minimum":1,"description":"Pressnummer"},"max_punkte":{"type":"integer","minimum":10,"maximum":1984,"description":"höchstens so viele Punkte, Standard 400"}},"required":["nr"],"additionalProperties":false},
"annotations":{"readOnlyHint":true,"openWorldHint":false}}
]})J";

// ===========================================================================
// Hilfen
// ===========================================================================
static char idText[68] = "null";            // id der laufenden Anfrage (Rohtext: Zahl oder Text in "")

static void hintergrund() { webHintergrund(); }

static const char *jaNein(bool b) { return b ? "true" : "false"; }

// Zahl als JSON-Feld (NaN/unendlich -> null)
static void zahl(const char *name, double v, uint8_t stellen, bool komma = true) {
  if (isfinite(v)) jsonf("\"%s\":%.*f%s", name, stellen, v, komma ? "," : "");
  else             jsonf("\"%s\":null%s", name, komma ? "," : "");
}

// Inhalt eines JSON-Strings: ASCII maskiert, gültiges UTF-8 bleibt, kaputte Folgen (abgeschnittene Namen) fallen weg
static void textInhalt(const char *t) {
  while (*t) {
    const uint8_t c = (uint8_t)*t;
    if (c < 0x80) { jsonZeichen(*t++); continue; }
    const int k = (c >= 0xF0 && c < 0xF8) ? 3 : (c >= 0xE0) && (c < 0xF0) ? 2 : (c >= 0xC2 && c < 0xE0) ? 1 : -1;
    bool ok = k > 0;
    for (int j = 1; ok && j <= k; j++) ok = ((uint8_t)t[j] & 0xC0) == 0x80;
    if (ok) { jsonText(t, (size_t)k + 1); t += k + 1; }
    else t++;
  }
}

static void textFeld(const char *name, const char *t, bool komma = true) {
  jsonf("\"%s\":\"", name);
  textInhalt(t);
  jsonf("\"%s", komma ? "," : "");
}

// N je Count (NaN ohne Faktor)
static double nProCount() {
  const double fa = fabs((double)cfg.faktor);
  return fa > 0.0 ? N_PRO_GRAMM / fa : NAN;
}

static const char *sensorText(uint8_t s) {
  return s == 0 ? "ok" : s == 1 ? "uebersteuert" : "eingefroren";
}

static const char *statusText(uint8_t s) {
  return s == PRESS_OK ? "OK" : s == PRESS_KRAFT_ANFAHRT ? "Kraft im Eilgang" : s == PRESS_GELOESCHT ? "geloescht"
                                                                                                  : "Abbruch";
}

static bool antriebFaehrt() { return presseLaeuft() || antrieb::beschaeftigt(); }

// ----- Antworten -----
static void fehlerSenden(int code, const char *text, int http = 200) {
  char puf[200];
  snprintf(puf, sizeof(puf), "{\"jsonrpc\":\"2.0\",\"id\":%s,\"error\":{\"code\":%d,\"message\":\"%s\"}}", idText, code,
           text);
  srv->sendHeader("Cache-Control", "no-store");
  srv->send(http, "application/json", puf);
}

static void ergebnisStart() {
  jsonStart("application/json");
  jsonf("{\"jsonrpc\":\"2.0\",\"id\":%s,\"result\":", idText);
}

static void ergebnisEnde() {
  jsonMaskierung(false);
  jsonf("}");
  jsonEnde();
}

// Ergebnis eines Werkzeugs: ein Textinhalt mit dem JSON dazwischen
static void werkzeugStart() {
  ergebnisStart();
  jsonf("{\"content\":[{\"type\":\"text\",\"text\":\"");
  jsonMaskierung(true);
}

static void werkzeugEnde() {
  jsonMaskierung(false);
  jsonf("\"}],\"isError\":false}");
  ergebnisEnde();
}

// Fehler bei der Ausführung (MCP: als Ergebnis mit isError, damit der Agent den Text sieht); text ASCII ohne "
static void werkzeugFehler(const char *text) {
  ergebnisStart();
  jsonf("{\"content\":[{\"type\":\"text\",\"text\":\"%s\"}],\"isError\":true}", text);
  ergebnisEnde();
}

// ----- Argumente -----
static JsonStelle argumente;               // params.arguments (leer, wenn keine)

// Ganzzahl-Argument; fehlt -> std. false: vorhanden, aber keine Zahl oder außerhalb [min, max]
static bool argZahl(const char *name, long std, long min, long max, long &wert) {
  JsonStelle v;
  wert = std;
  if (!jsonlesen::feld(argumente, name, v) || jsonlesen::art(v) == 'n') return true;   // fehlt bzw. null
  double d;
  if (!jsonlesen::alsZahl(v, d) || d != floor(d) || d < (double)min || d > (double)max) return false;
  wert = (long)d;
  return true;
}

static bool argBool(const char *name, bool std, bool &wert) {
  JsonStelle v;
  wert = std;
  if (!jsonlesen::feld(argumente, name, v) || jsonlesen::art(v) == 'n') return true;
  return jsonlesen::alsBool(v, wert);
}

// Los aus Argument "los" oder das aktive; 0 = Fehler schon gesendet
static uint16_t argLos(SitzungMeta &m, uint32_t &anzahl) {
  long los;
  if (!argZahl("los", 0, 1, 65535, los)) { werkzeugFehler("Argument los ungueltig"); return 0; }
  if (los == 0) los = sitzungAktiv();
  if (los == 0) { werkzeugFehler("Kein Los angegeben und keines aktiv - Los-id aus lose_auflisten angeben"); return 0; }
  if (!sitzungMetaLesen((uint16_t)los, m, anzahl)) { werkzeugFehler("Los nicht gefunden"); return 0; }
  return (uint16_t)los;
}

// ===========================================================================
// Werkzeuge
// ===========================================================================
static void wStatus() {
  const antrieb::Status s = antrieb::status();
  char grund[80] = "";
  const bool bereit = presseBereit(grund, sizeof(grund));
  const double spmm = mot.schritteProMm > 0.0f ? mot.schritteProMm : NAN;

  werkzeugStart();
  jsonf("{\"zeit_unix\":%lu,\"laufzeit_s\":%lu,\"firmware\":\"%s\",\"firmware_datum\":\"%s\",\"bereit\":%s,",
        (unsigned long)zeitJetzt(), (unsigned long)(millis() / 1000), FW_VERSION, fwDatum(), jaNein(bereit));
  textFeld("grund", grund);
  jsonf("\"antrieb\":{\"zustand\":\"%s\",\"beschaeftigt\":%s,\"alarm\":%s,\"referenziert\":%s,\"letzter_stopp\":\"%s\",",
        antrieb::zustandText(s.zustand), jaNein(antrieb::beschaeftigt()), jaNein(s.alarm), jaNein(s.referenziert),
        antrieb::stoppText(s.letzterStopp));
  zahl("position_mm", s.position / spmm, 3, false);
  jsonf("},");
  zahl("kraft_N", adsOk ? inGramm(filterMittel()) * N_PRO_GRAMM : NAN, 2);
  jsonf("\"sensor\":\"%s\",\"adc_ok\":%s,\"simulation\":%s,\"auftrag_laeuft\":%s,\"presse_laeuft\":%s,",
        sensorText(s.sensor), jaNein(adsOk), jaNein(motorSimulation()), jaNein(auftragLaeuft()), jaNein(presseLaeuft()));
  jsonf("\"hub_kalibriert_seit_einschalten\":%s,\"einrichtung\":{\"antrieb_geprueft\":%s,\"fertig\":%s},",
        jaNein(motorEndpunktAktuell()), jaNein(cfg.einrichtung & EINR_ANTRIEB_GEPRUEFT),
        jaNein(cfg.einrichtung & EINR_FERTIG));
  if (sitzungAktiv()) {
    const SitzungMeta &m = sitzungAktivMeta();
    jsonf("\"los_aktiv\":{\"id\":%u,", m.id);
    textFeld("name", m.name);
    jsonf("\"pressen\":%lu},", (unsigned long)sitzungAnzahlGueltig(m.id));
  } else {
    jsonf("\"los_aktiv\":null,");
  }
  uint32_t b, g;
  speicherBelegung(b, g);
  jsonf("\"speicher\":{\"belegt_byte\":%lu,\"gesamt_byte\":%lu},", (unsigned long)b, (unsigned long)g);
  const WlanStatus ws = wlanStatus();
  jsonf("\"wlan\":{\"name\":\"%s\",\"ip\":\"%s\",\"rssi_dbm\":%ld,\"hotspot\":%s}}", ws.name ? ws.name : "",
        ws.ip.toString().c_str(), ws.rssi, jaNein(ws.hotspot));
  werkzeugEnde();
}

static void wKonfiguration() {
  const double spmm = mot.schritteProMm > 0.0f ? mot.schritteProMm : NAN;
  const double uv = ads.microvoltsPerCount();
  const double fa = fabs((double)cfg.faktor);
  const double N = N_PRO_GRAMM;

  werkzeugStart();
  jsonf("{\"adc\":{\"takt_hz\":%.0f,\"stufe_sps\":%g,\"rate_sps\":%g,\"pga\":%u,\"uv_pro_count\":%.6g,", (double)ADS_TAKT_HZ,
        (double)ads.stufe(), (double)ads.sampleRate(), ads.gain(), uv);
  jsonf("\"vref_v\":%.3f,\"erregung_v\":%.2f,\"dauerbetrieb\":%s},", (double)VREF_V, (double)ERREGUNG_V,
        jaNein(ads.isContinuous()));

  jsonf("\"waage\":{\"nennlast_N\":%.1f,\"tara_counts\":%.1f,\"faktor_counts_pro_g\":%.5f,\"kalibriert\":%s,",
        NENNLAST_G * N, cfg.tara, (double)cfg.faktor, jaNein(cfg.kalibriert));
  zahl("empfindlichkeit_mv_v", fa * NENNLAST_G * uv / 1000.0 / ERREGUNG_V, 4);
  zahl("aufloesung_N_pro_count", nProCount(), 7);
  jsonf("\"glaettung_ms\":%u,\"glaettung_ist_s\":%.4f,\"warngrenze_N\":%.1f,\"alarmgrenze_N\":%.1f},",
        cfg.filterMs, cfg.filterMs ? filterSekunden() : 0.0, WARNGRENZE_G * N, ALARMGRENZE_G * N);

  jsonf("\"antrieb\":{\"schritte_pro_mm\":%.4f,\"v_suche_mm_s\":%.3f,\"v_fahrt_mm_s\":%.3f,\"beschl_mm_s2\":%.1f,",
        (double)mot.schritteProMm, (double)mot.vSuchMmS, (double)mot.vFahrtMmS, (double)mot.accMmS2);
  jsonf("\"hub_mm\":%.2f,\"kontakt_N\":%.3f,\"max_kraft_eingestellt_N\":%.1f,\"max_kraft_wirksam_N\":%.1f,",
        (double)mot.hubMm, mot.kontaktG * N, mot.maxKraftG * N, motorMaxKraftG() * N);
  jsonf("\"ueberlauf_schritte\":%ld,\"dir_ab\":%u,\"invertiert\":%u,\"ena_modus\":%u,\"alm_modus\":%u,\"kal_rueck_mm\":%.2f,",
        (long)mot.ueberSchritte, mot.dirAb, mot.invertiert, mot.enaModus, mot.almModus, mot.kalRueck100 * 0.01);
  zahl("nachgiebigkeitsausgleich_um_pro_N", motorNachgiebigkeit(), 3, false);
  jsonf("},");

  jsonf("\"hub_kalibrierung\":{\"gueltig\":%s,\"seit_einschalten\":%s,\"beendet_durch\":\"%s\",", jaNein(mot.kalGueltig),
        jaNein(motorEndpunktAktuell()), mot.kalGrund == 2 ? "Maximalkraft" : mot.kalGrund == 1 ? "Ueberlauf" : "-");
  zahl("kontakt_unter_start_mm", mot.kalGueltig ? mot.kalTiefe / spmm : NAN, 3);
  zahl("endpunkt_nach_kontakt_mm", mot.kalGueltig ? mot.kalEnde / spmm : NAN, 4);
  zahl("kraft_endpunkt_N", mot.kalGueltig ? mot.kalKraftG * N : NAN, 1, false);
  jsonf("},");

  jsonf("\"presse\":{\"anfahrt_mm\":%.2f,\"v_press_mm_s\":%.3f,\"halt_ms\":%lu,\"v_anfahrt_mm_s\":%.2f,\"v_rueck_mm_s\":%.2f,",
        (double)pres.anfahrtMm, (double)pres.vPressMmS, (unsigned long)pres.haltMs, (double)pres.vAnfahrtMmS,
        (double)pres.vRueckMmS);
  jsonf("\"pressweg_max_mm\":%.1f,\"kurvenpunkte_max\":%u,\"kraft_aufloesung_kurve_N\":%.3f},", (double)PRESSWEG_MAX_MM,
        PRESSE_PUNKTE_MAX, (double)KRAFT_N_PRO_STUFE);

  const SimEinst &se = motorSimEinst();
  jsonf("\"simulation\":{\"aktiv\":%s,\"werkzeug_mm\":%.2f,\"weg_mm\":%.2f,\"fmin_N\":%.1f,\"fmax_N\":%.1f,",
        jaNein(motorSimulation()), (double)se.werkzeugMm, (double)se.wegMm, se.fminG * N, se.fmaxG * N);
  jsonf("\"rauschen_N\":%.2f,\"riss_prozent\":%.1f,\"spitze_prozent\":%.1f},", se.rauschenG * N,
        (double)se.rissProzent, (double)se.spitzeProzent);

  // docs/hardware.md, Abschnitt Wägezelle
  jsonf("\"datenblatt_waegezelle\":{\"nennlast_kg\":50,\"empfindlichkeit_mv_v\":\"1.0-2.0\",\"nichtlinearitaet_prozent_fs\":0.5,"
        "\"hysterese_prozent_fs\":0.3,\"wiederholbarkeit_prozent_fs\":0.3,");
  jsonf("\"kriechen_30min_prozent_fs\":0.1,\"tk_nullpunkt_prozent_fs_je_10K\":0.1,\"tk_spanne_prozent_fs_je_10K\":0.1,"
        "\"sichere_ueberlast_prozent_fs\":120,\"bruchlast_prozent_fs\":150}}");
  werkzeugEnde();
}

// Felder einer Rauschmessung (ohne Klammern, ohne Komma am Ende)
static void rauschFelder(const RauschErgebnis &e, double nc) {
  jsonf("\"sps\":%g,\"rate_ist_sps\":%.2f,\"n\":%lu,\"verloren\":%lu,\"uebersteuert\":%s,", (double)e.sps, e.rateIst,
        (unsigned long)e.n, (unsigned long)e.verloren, jaNein(e.clip));
  zahl("sigma_counts", e.sigma, 3);
  zahl("sigma_N", e.sigma * nc, 5);
  zahl("sigma_10sps_N", e.sigma10 > 0.0 ? e.sigma10 * nc : NAN, 5);
  zahl("spitze_spitze_N", (double)(e.maximum - e.minimum) * nc, 4);
  zahl("enob_bit", e.sigma > 0.0 ? log2(16777216.0 / e.sigma) : NAN, 2);
  zahl("rauschfrei_bit", e.sigma > 0.0 ? log2(16777216.0 / (6.6 * e.sigma)) : NAN, 2, false);
}

// Steifigkeit (Feld "steifigkeit", mit Komma dahinter). Quelle 1: die gespeicherte Steifigkeitsprüfung der Seite
// Waage & Antrieb (/steif.json, Aufbau README). Quelle 2: die Hub-Kalibrierung, aber nur mit genug Weg und Kraft
// über dem Kontakt - sie fährt meist nur wenige Schritte darüber (mp ueber), dann ist die Sekante
// Kontaktschwelle -> Endpunkt reine Messunsicherheit und wird nicht als Steifigkeit ausgegeben.
static void steifigkeitSenden(bool messpunkte) {
  // --- Prüfung aus /steif.json (der Browser schreibt sie, daher alles Gelesene einzeln prüfen) ---
  char *text = nullptr;
  size_t textN = 0;
  {
    File f = LittleFS.open(STEIF_DATEI, "r");
    if (f && f.size() >= 2 && f.size() <= STEIF_MAX) {
      text = (char *)malloc(f.size());
      if (text) textN = f.read((uint8_t *)text, f.size());
    }
    if (f) f.close();
  }
  const JsonStelle wurzel{text, textN};
  JsonStelle erg{}, einst{}, v;
  const bool hatPruefung = text && jsonlesen::feld(wurzel, "erg", erg) && jsonlesen::art(erg) == '{';
  if (hatPruefung) jsonlesen::feld(wurzel, "einst", einst);
  auto wert = [](const JsonStelle &obj, const char *name) {
    JsonStelle w;
    double d;
    return (jsonlesen::feld(obj, name, w) && jsonlesen::alsZahl(w, d) && isfinite(d)) ? d : NAN;
  };
  const double kGmm = hatPruefung ? wert(erg, "k_g_mm") : NAN;          // g je mm
  const bool pruefOk = isfinite(kGmm) && kGmm > 0.0;
  const double pruefNmm = pruefOk ? kGmm * N_PRO_GRAMM : NAN;

  // --- Hub-Kalibrierung ---
  const double spmm = mot.schritteProMm > 0.0f ? mot.schritteProMm : NAN;
  const bool kalDa = mot.kalGueltig && mot.kalEnde > 0 && isfinite(spmm);
  const double wegMm = kalDa ? mot.kalEnde / spmm : NAN;
  const double kraftN = kalDa ? mot.kalKraftG * N_PRO_GRAMM : NAN;
  const double schwelleN = mot.kontaktG * N_PRO_GRAMM;
  const char *kalGrund = "";
  if (!kalDa)                                                       kalGrund = "keine Hub-Kalibrierung gespeichert";
  else if (wegMm < STEIF_WEG_MIN_MM)                                kalGrund = "faehrt zu wenig ueber den Kontakt (mp ueber erhoehen)";
  else if (kraftN < STEIF_KRAFT_MIN_N || kraftN < 10.0 * schwelleN) kalGrund = "Kraft am Endpunkt zu klein";
  const bool kalOk = kalGrund[0] == '\0';
  const double kalNmm = kalOk ? kraftN / wegMm : NAN;

  const double nmm = pruefOk ? pruefNmm : kalNmm;
  jsonf("\"steifigkeit\":{\"ermittelt\":%s,\"quelle\":%s,\"grund\":\"%s\",", jaNein(pruefOk || kalOk),
        pruefOk ? "\"Steifigkeitspruefung\"" : kalOk ? "\"Hub-Kalibrierung\"" : "null",
        (pruefOk || kalOk) ? "" : "Noch nicht ermittelt: Steifigkeitspruefung auf der Seite Waage & Antrieb ausfuehren");
  zahl("steifigkeit_N_pro_mm", nmm, 1);
  zahl("nachgiebigkeit_um_pro_N", 1000.0 / nmm, 4);

  // Prüfung: Kennwerte in N, Messpunkte unverändert (g)
  if (hatPruefung) {
    jsonf("\"pruefung\":{\"gueltig\":%s,", jaNein(pruefOk));
    const double zeit = wert(wurzel, "zeit");
    if (isfinite(zeit) && zeit > 0) jsonf("\"zeit_unix\":%.0f,", zeit);
    else                            jsonf("\"zeit_unix\":null,");
    zahl("zielkraft_N", wert(einst, "ziel_g") * N_PRO_GRAMM, 1);
    zahl("spitzenkraft_N", wert(erg, "spitze_g") * N_PRO_GRAMM, 2);
    zahl("weg_bei_spitze_mm", wert(erg, "x_spitze_mm"), 4);
    zahl("steifigkeit_N_pro_mm", pruefNmm, 1);
    zahl("nachgiebigkeit_um_pro_N", 1000.0 / pruefNmm, 4);
    zahl("r2", wert(erg, "r2"), 6);
    zahl("linearitaet_prozent", wert(erg, "lin_prozent"), 3);
    zahl("hysterese_prozent", wert(erg, "hyst_prozent"), 3);
    zahl("nullpunktrueckkehr_N", wert(erg, "null_g") * N_PRO_GRAMM, 4);
    zahl("geraden_nullpunkt_mm", wert(erg, "x0_mm"), 4);
    zahl("geradenpunkte", wert(erg, "n"), 0);
    zahl("gerade_von_mm", wert(erg, "xa_mm"), 4);
    zahl("gerade_bis_mm", wert(erg, "xb_mm"), 4);
    zahl("faktor_bei_pruefung", wert(einst, "faktor"), 5);
    zahl("faktor_aktuell", cfg.faktor, 5, false);
    if (messpunkte && jsonlesen::feld(wurzel, "punkte", v) && jsonlesen::art(v) == '[') {
      jsonf(",\"messpunkte_hinweis\":\"phase null/belasten/entlasten, Weg ab Matrizen-Endpunkt, Kraft und Streuung in g\","
            "\"messpunkte_spalten\":[\"phase\",\"weg_mm\",\"kraft_g\",\"streuung_g\"],\"messpunkte\":");
      jsonText(v.p, v.n);
    }
    jsonf("},");
  } else {
    jsonf("\"pruefung\":null,");
  }
  free(text);

  jsonf("\"hub_kalibrierung\":{\"aussagekraeftig\":%s,\"grund\":\"%s\",\"seit_einschalten\":%s,", jaNein(kalOk), kalGrund,
        jaNein(motorEndpunktAktuell()));
  jsonf("\"mindestens\":{\"weg_mm\":%.2f,\"kraft_N\":%.0f},", STEIF_WEG_MIN_MM, STEIF_KRAFT_MIN_N);
  zahl("kontaktschwelle_N", schwelleN, 3);
  zahl("weg_mm", wegMm, 4);
  zahl("kraft_N", kraftN, 1);
  zahl("steifigkeit_N_pro_mm", kalNmm, 1, false);
  jsonf("}},");
}

static void wDiagnose() {
  bool verlauf;
  if (!argBool("verlauf", true, verlauf)) { werkzeugFehler("Argument verlauf muss true oder false sein"); return; }
  const double nc = nProCount();
  const antrieb::Status s = antrieb::status();
  const bool ruhig = !antriebFaehrt() && !auftragLaeuft();
  const uint32_t jetzt = millis();

  werkzeugStart();
  jsonf("{\"antrieb_ruhig_jetzt\":%s,", jaNein(ruhig));

  // --- Live-Statistik (livedaten.cpp) ---
  if (webErgId > 0) {
    const RauschErgebnis &e = webErg;
    jsonf("\"rauschen_live\":{\"fenster_s\":%.2f,", (double)webStatSek);
    rauschFelder(e, nc);
    jsonf(",");
    zahl("sigma_geglaettet_N", webErgGlatt > 0.0 ? webErgGlatt * nc : NAN, 5);
    zahl("mittel_ueber_tara_N", (e.mittel - cfg.tara) * nc, 3, false);
    jsonf("},");
  } else {
    jsonf("\"rauschen_live\":null,");
  }

  // --- letzte Rauschanalyse / letzter Rauschvergleich ---
  RauschErgebnis r;
  uint32_t tz;
  if (letzteRauschanalyse(r, tz)) {
    jsonf("\"rauschanalyse\":{\"vor_s\":%lu,", (unsigned long)((jetzt - tz) / 1000));
    rauschFelder(r, nc);
    jsonf("},");
  } else {
    jsonf("\"rauschanalyse\":null,");
  }
  const RauschErgebnis *rv;
  const uint8_t nv = letzterRauschvergleich(rv, tz);
  if (nv > 0) {
    jsonf("\"rauschvergleich\":{\"vor_s\":%lu,\"raten\":[", (unsigned long)((jetzt - tz) / 1000));
    for (uint8_t i = 0; i < nv; i++) {
      jsonf("%s{", i ? "," : "");
      rauschFelder(rv[i], nc);
      jsonf("}");
    }
    jsonf("]},");
  } else {
    jsonf("\"rauschvergleich\":null,");
  }

  // --- Nullpunkt in Ruhe (nullpunkt.h) ---
  const NullpunktVerlauf &np = nullpunktVerlauf();
  const uint16_t n = np.anzahl();
  double sx = 0, sy = 0, sxx = 0, sxy = 0, ymin = INFINITY, ymax = -INFINITY;
  for (uint16_t i = 0; i < n; i++) {
    const NullpunktEintrag &e = np.eintrag(i);
    const double x = -(double)(jetzt - e.tMs) / 3600000.0;              // h, negativ = vor jetzt
    const double y = ((double)e.mittel - cfg.tara) * nc;
    sx += x; sy += y; sxx += x * x; sxy += x * y;
    if (y < ymin) ymin = y;
    if (y > ymax) ymax = y;
  }
  const double nenner = n * sxx - sx * sx;
  jsonf("\"nullpunkt\":{\"tara_counts\":%.1f,\"intervall_s\":%lu,\"eintraege\":%u,", cfg.tara,
        (unsigned long)(NullpunktVerlauf::ABSCHNITT_MS / 1000), n);
  zahl("aktuell_N", adsOk && ruhig ? (filterMittel() - cfg.tara) * nc : NAN, 3);
  zahl("drift_N_pro_h", n >= 3 && nenner > 0.0 ? (n * sxy - sx * sy) / nenner : NAN, 4);
  zahl("spanne_N", n > 0 ? ymax - ymin : NAN, 4, false);
  if (verlauf) {
    jsonf(",\"verlauf_spalten\":[\"vor_s\",\"mittel_N\",\"sigma_N\",\"ruhe_s\"],\"verlauf\":[");
    for (uint16_t i = 0; i < n; i++) {
      const NullpunktEintrag &e = np.eintrag(i);
      jsonf("%s[%lu,%.4f,%.5f,%.1f]", i ? "," : "", (unsigned long)((jetzt - e.tMs) / 1000),
            ((double)e.mittel - cfg.tara) * nc, e.sigma100 * 0.01 * nc, e.ruheDs * 0.1);
      if ((i & 63) == 63) hintergrund();
    }
    jsonf("]");
  }
  jsonf("},");

  steifigkeitSenden(verlauf);

  // --- Datenfluss ---
  jsonf("\"datenfluss\":{\"verlorene_messwerte_gesamt\":%lu,\"ringpuffer_max\":%lu,\"ringpuffer_groesse\":%lu,"
        "\"sensor\":\"%s\"}}",
        (unsigned long)ads.overruns(), (unsigned long)ads.ringMaximum(), (unsigned long)ADS1256::RING_GROESSE,
        sensorText(s.sensor));
  werkzeugEnde();
}

static bool listeErste = true;

static void losEintrag(const SitzungMeta &m, uint32_t anzahl, void *) {
  jsonf("%s{\"id\":%u,", listeErste ? "" : ",", m.id);
  textFeld("name", m.name);
  textFeld("notiz", m.notiz);
  jsonf("\"pressen\":%lu,\"erstellt_unix\":%lu,\"aktiv\":%s}", (unsigned long)anzahl, (unsigned long)m.erstellt,
        jaNein(m.id == sitzungAktiv()));
  listeErste = false;
}

static void wLose() {
  uint32_t b, g;
  speicherBelegung(b, g);
  werkzeugStart();
  jsonf("{\"aktiv\":%u,\"speicher\":{\"belegt_byte\":%lu,\"gesamt_byte\":%lu},\"lose\":[", sitzungAktiv(),
        (unsigned long)b, (unsigned long)g);
  listeErste = true;
  sitzungenAuflisten(losEintrag, nullptr);
  jsonf("]}");
  werkzeugEnde();
}

// Kennwerte einer Pressung als JSON-Objekt (Schlüssel wie im JSON-Export /sitzung/export, Einstellungen flach)
static void presseObjekt(const PressKopf &k) {
  jsonf("{\"nr\":%lu,\"zeit_unix\":%lu,\"status\":\"%s\",\"endgrund\":\"%s\",\"kontakt\":%u,\"simuliert\":%u,",
        (unsigned long)k.nr, (unsigned long)k.zeit, statusText(k.status), antrieb::stoppText((antrieb::Stopp)k.endGrund),
        k.kontakt, k.simuliert);
  zahl("kontaktMm", k.kontaktMm, 4); zahl("endMm", k.endMm, 4); zahl("tiefeMm", k.tiefeMm, 4);
  zahl("fmaxN", k.fmaxN, 2); zahl("fmaxMm", k.fmaxMm, 4); zahl("fendN", k.fendN, 2); zahl("fhaltN", k.fhaltN, 2);
  zahl("fmittelN", k.fmittelN, 2); zahl("fsigmaN", k.fsigmaN, 3); zahl("fminN", k.fminN, 2);
  zahl("fspanneN", k.fspanneN, 2); zahl("arbeitJ", k.arbeitJ, 4); zahl("presszeitS", k.presszeitS, 3);
  zahl("zykluszeitS", k.zykluszeitS, 2);
  jsonf("\"proben\":%lu,\"verloren\":%lu,\"punkte\":%u,\"tara\":%.1f,\"faktor\":%.5f,\"sps\":%g,",
        (unsigned long)k.proben, (unsigned long)k.verloren, k.punkte, (double)k.tara, (double)k.faktor, (double)k.sps);
  jsonf("\"vPressMmS\":%.3f,\"anfahrtMm\":%.2f,\"haltMs\":%lu}", (double)k.vPressMmS, (double)k.anfahrtMm,
        (unsigned long)k.haltMs);
}

// zusatz.json unverändert (beim Senden maskiert), "{}" ohne Datei
static void zusatzSenden(uint16_t id) {
  char p[40];
  sitzungPfad(p, sizeof(p), id, "zusatz.json");
  File f = LittleFS.open(p, "r");
  if (!f || f.size() < 2) { if (f) f.close(); jsonf("{}"); return; }
  char puf[256];
  for (;;) {
    const int n = f.read((uint8_t *)puf, sizeof(puf));
    if (n <= 0) break;
    jsonText(puf, (size_t)n);
    hintergrund();
  }
  f.close();
}

static void wLos() {
  SitzungMeta m;
  uint32_t anzahl;
  const uint16_t id = argLos(m, anzahl);
  if (!id) return;
  long ab, max;
  bool zusatz;
  if (!argZahl("ab", 1, 1, 0x7FFFFFFFL, ab)) { werkzeugFehler("Argument ab ungueltig (ab 1)"); return; }
  if (!argZahl("max", LOS_MAX_STANDARD, 1, LOS_MAX_GRENZE, max)) { werkzeugFehler("Argument max ungueltig (1..500)"); return; }
  if (!argBool("zusatz", true, zusatz)) { werkzeugFehler("Argument zusatz muss true oder false sein"); return; }
  if (antriebFaehrt()) { werkzeugFehler("Antrieb faehrt - nach der Pressung erneut versuchen"); return; }

  werkzeugStart();
  jsonf("{\"los\":{\"id\":%u,", m.id);
  textFeld("name", m.name);
  textFeld("notiz", m.notiz);
  jsonf("\"erstellt_unix\":%lu,\"aktiv\":%s},\"pressen_gueltig\":%lu,\"nummern_vergeben\":%lu,",
        (unsigned long)m.erstellt, jaNein(id == sitzungAktiv()), (unsigned long)sitzungAnzahlGueltig(id),
        (unsigned long)anzahl);
  if (zusatz) {
    jsonf("\"zusatz\":");
    zusatzSenden(id);
    jsonf(",");
  }
  jsonf("\"ab\":%ld,\"pressen\":[", ab);

  char ix[40];
  sitzungPfad(ix, sizeof(ix), id, "index.bin");
  File f = LittleFS.open(ix, "r");
  uint32_t naechste = 0;
  if (f && (uint32_t)ab <= anzahl && f.seek((uint32_t)(ab - 1) * sizeof(PressKopf))) {
    PressKopf k;
    long gesendet = 0;
    while (f.read((uint8_t *)&k, sizeof(k)) == sizeof(k) && k.magic == PRESS_MAGIC) {
      if (k.status == PRESS_GELOESCHT) continue;
      if (gesendet == max) { naechste = k.nr; break; }
      if (gesendet) jsonf(",");
      presseObjekt(k);
      if ((++gesendet & 15) == 0) hintergrund();
    }
  }
  if (f) f.close();
  if (naechste) jsonf("],\"naechste_nr\":%lu}", (unsigned long)naechste);
  else          jsonf("],\"naechste_nr\":null}");
  werkzeugEnde();
}

static void wKurve() {
  SitzungMeta m;
  uint32_t anzahl;
  const uint16_t id = argLos(m, anzahl);
  if (!id) return;
  long nr, maxp;
  if (!argZahl("nr", 0, 1, 0x7FFFFFFFL, nr) || nr == 0) { werkzeugFehler("Argument nr fehlt oder ungueltig (ab 1)"); return; }
  if (!argZahl("max_punkte", KURVE_STANDARD, 10, PRESSE_PUNKTE_MAX, maxp)) {
    werkzeugFehler("Argument max_punkte ungueltig (10..1984)");
    return;
  }
  if (antriebFaehrt()) { werkzeugFehler("Antrieb faehrt - nach der Pressung erneut versuchen"); return; }
  char pf[40];
  pressePfad(pf, sizeof(pf), id, (uint32_t)nr);
  File f = LittleFS.open(pf, "r");
  PressKopf k;
  if (!f || f.read((uint8_t *)&k, sizeof(k)) != sizeof(k) || k.magic != PRESS_MAGIC) {
    if (f) f.close();
    werkzeugFehler("Pressung nicht gefunden (Nummer zu gross oder geloescht)");
    return;
  }
  uint16_t gruppe = (uint16_t)((k.punkte + maxp - 1) / maxp);   // je so viele gespeicherte Punkte einer
  if (gruppe == 0) gruppe = 1;

  werkzeugStart();
  jsonf("{\"los\":%u,\"pressung\":", id);
  presseObjekt(k);
  jsonf(",\"gruppe\":%u,\"punkt_mm\":%.5f,\"spalten\":[\"weg_mm\",\"kraft_N\",\"t_ms\"],\"kurve\":[", gruppe,
        (double)k.punktMm * gruppe);
  PressPunkt puf[64];
  uint16_t i = 0, inGruppe = 0, gueltig = 0;
  double sWeg = 0.0, sKraft = 0.0;
  uint16_t tLetzt = 0;
  bool erste = true;
  while (i < k.punkte) {
    const uint16_t mm = (uint16_t)min<uint32_t>(64u, (uint32_t)(k.punkte - i));
    if ((size_t)f.read((uint8_t *)puf, mm * sizeof(PressPunkt)) != mm * sizeof(PressPunkt)) break;
    for (uint16_t j = 0; j < mm; j++, i++) {
      const PressPunkt &p = puf[j];
      if (p.kraft != PUNKT_LEER) {
        sWeg += k.startMm + i * k.punktMm;
        sKraft += p.kraft * KRAFT_N_PRO_STUFE;
        tLetzt = p.tMs;
        gueltig++;
      }
      if (++inGruppe == gruppe || i + 1 == k.punkte) {
        if (gueltig) {
          jsonf("%s[%.4f,%.2f,%u]", erste ? "" : ",", sWeg / gueltig, sKraft / gueltig, tLetzt);
          erste = false;
        }
        inGruppe = gueltig = 0;
        sWeg = sKraft = 0.0;
      }
    }
    hintergrund();
  }
  f.close();
  jsonf("]}");
  werkzeugEnde();
}

struct Werkzeug {
  const char *name;
  void (*fn)();
};
static const Werkzeug WERKZEUG_LISTE[] = {
    {"geraet_status", wStatus},   {"geraet_konfiguration", wKonfiguration}, {"messkette_diagnose", wDiagnose},
    {"lose_auflisten", wLose},    {"los_uebersicht", wLos},                 {"pressung_kurve", wKurve},
};

// ===========================================================================
// JSON-RPC
// ===========================================================================
static void initialisieren(const JsonStelle &anfrage) {
  static const char *const PFAD[] = {"params", "protocolVersion"};
  JsonStelle v;
  char gewuenscht[16] = "";
  if (jsonlesen::pfad(anfrage, PFAD, 2, v)) jsonlesen::alsText(v, gewuenscht, sizeof(gewuenscht));
  const char *version = PROTOKOLL_STANDARD;
  for (const char *p : PROTOKOLLE)
    if (strcmp(gewuenscht, p) == 0) version = p;

  ergebnisStart();
  jsonf("{\"protocolVersion\":\"%s\",\"capabilities\":{\"tools\":{\"listChanged\":false}},", version);
  jsonf("\"serverInfo\":{\"name\":\"opensmartpress\",\"title\":\"OpenSmartPress\",\"version\":\"%s\"},\"instructions\":\"",
        FW_VERSION);
  jsonMaskierung(true);
  jsonText(ANLEITUNG, sizeof(ANLEITUNG) - 1);
  jsonMaskierung(false);
  jsonf("\"}");
  ergebnisEnde();
}

static void werkzeugAufrufen(const JsonStelle &anfrage) {
  static const char *const PFAD_NAME[] = {"params", "name"};
  static const char *const PFAD_ARG[] = {"params", "arguments"};
  JsonStelle v;
  char name[32];
  if (!jsonlesen::pfad(anfrage, PFAD_NAME, 2, v) || !jsonlesen::alsText(v, name, sizeof(name))) {
    fehlerSenden(-32602, "params.name fehlt");
    return;
  }
  argumente = JsonStelle{};
  if (jsonlesen::pfad(anfrage, PFAD_ARG, 2, v)) {
    const char a = jsonlesen::art(v);
    if (a == '{') argumente = v;
    else if (a != 'n') { fehlerSenden(-32602, "params.arguments muss ein Objekt sein"); return; }
  }
  for (const Werkzeug &w : WERKZEUG_LISTE) {
    if (strcmp(name, w.name) == 0) { w.fn(); return; }
  }
  fehlerSenden(-32602, "Werkzeug unbekannt (siehe tools/list)");
}

// Origin-Prüfung gegen DNS-Rebinding: ohne Origin (Agent, kein Browser) erlaubt, sonst nur IP, localhost, *.local
static bool ursprungErlaubt() {
  const String o = srv->header("Origin");
  if (o.length() == 0) return true;
  const int a = o.indexOf("://");
  if (a < 0) return false;                               // auch "null" (Sandbox, Datei)
  String h = o.substring(a + 3);
  if (h.startsWith("[")) return true;                    // IPv6-Adresse
  const int e = h.indexOf(':');
  if (e >= 0) h = h.substring(0, e);
  const int s = h.indexOf('/');
  if (s >= 0) h = h.substring(0, s);
  h.toLowerCase();
  if (h == "localhost" || h.endsWith(".local")) return true;
  uint8_t punkte = 0;
  for (size_t i = 0; i < h.length(); i++) {
    if (h[i] == '.') punkte++;
    else if (h[i] < '0' || h[i] > '9') return false;
  }
  return punkte == 3 && h.length() >= 7;
}

static void mcpPost() {
  strcpy(idText, "null");
  if (!ursprungErlaubt()) { srv->send(403, "text/plain", "Origin nicht erlaubt"); return; }
  const String &rumpf = srv->arg("plain");
  const JsonStelle anfrage{rumpf.c_str(), rumpf.length()};
  const char art = jsonlesen::art(anfrage);
  if (art == '[') { fehlerSenden(-32600, "Batch-Anfragen werden nicht unterstuetzt"); return; }
  if (art != '{') { fehlerSenden(-32700, "Kein JSON-Objekt", 400); return; }

  JsonStelle v;
  const bool hatId = jsonlesen::feld(anfrage, "id", v) && jsonlesen::art(v) != 'n';
  if (!hatId) {                                          // Benachrichtigung oder Antwort an uns: nichts zu tun
    srv->send(202, "text/plain", "");
    return;
  }
  const char ia = jsonlesen::art(v);
  if (v.n >= sizeof(idText) || !(ia == '"' || ia == '-' || (ia >= '0' && ia <= '9'))) {
    fehlerSenden(-32600, "id muss Zahl oder Text sein");
    return;
  }
  memcpy(idText, v.p, v.n);
  idText[v.n] = '\0';

  char methode[40];
  if (!jsonlesen::feld(anfrage, "method", v) || !jsonlesen::alsText(v, methode, sizeof(methode))) {
    fehlerSenden(-32600, "method fehlt");
    return;
  }
  if (strcmp(methode, "initialize") == 0) {
    initialisieren(anfrage);
  } else if (strcmp(methode, "ping") == 0) {
    ergebnisStart();
    jsonf("{}");
    ergebnisEnde();
  } else if (strcmp(methode, "tools/list") == 0) {
    ergebnisStart();
    jsonText(WERKZEUGE, sizeof(WERKZEUGE) - 1);
    ergebnisEnde();
  } else if (strcmp(methode, "tools/call") == 0) {
    werkzeugAufrufen(anfrage);
  } else {
    fehlerSenden(-32601, "Methode nicht unterstuetzt");
  }
}

static void mcpNichtErlaubt() {
  srv->sendHeader("Allow", "POST");
  srv->send(405, "text/plain", "MCP: nur POST (kein Ereignisstrom)");
}

void mcpWebRouten() {
  srv = &webServer();
  srv->on("/mcp", HTTP_POST, mcpPost);
  srv->on("/mcp", HTTP_GET, mcpNichtErlaubt);
  srv->on("/mcp", HTTP_DELETE, mcpNichtErlaubt);
}
