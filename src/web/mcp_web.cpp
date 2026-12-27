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
 * Ergebnis eines Werkzeugs: ein Textinhalt, der selbst JSON ist (jsonEscaping() maskiert ihn beim Senden).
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

static const char *const PROTOCOLS[] = {"2025-11-25", "2025-06-18", "2025-03-26", "2024-11-05"};
static const char PROTOCOL_DEFAULT[] = "2025-06-18";

static constexpr uint16_t BATCH_MAX_DEFAULT   = 100;
static constexpr uint16_t BATCH_MAX_LIMIT     = 500;
static constexpr uint16_t CURVE_DEFAULT     = 400;
// Steifigkeit aus der Hub-Kalibrierung erst ab so viel Weg und Kraft über dem Kontakt (sonst nur Messunsicherheit:
// 1 Schritt = 1,25 µm bei 800 Schritten/mm, Kontaktschwelle ~1 N, Hysterese der Zelle 0,3 % FS = 1,5 N)
static constexpr double   STIFF_PATH_MIN_MM   = 0.05;
static constexpr double   STIFF_FORCE_MIN_N  = 20.0;

// ===========================================================================
// Texte für den Agenten (UTF-8; werden beim Senden maskiert)
// ===========================================================================
static const char INSTRUCTIONS[] =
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
static const char TOOLS[] = R"J({"tools":[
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

static void background() { webBackground(); }

static const char *yesNo(bool b) { return b ? "true" : "false"; }

// Zahl als JSON-Feld (NaN/unendlich -> null)
static void number(const char *name, double v, uint8_t decimals, bool comma = true) {
  if (isfinite(v)) jsonf("\"%s\":%.*f%s", name, decimals, v, comma ? "," : "");
  else             jsonf("\"%s\":null%s", name, comma ? "," : "");
}

// Inhalt eines JSON-Strings: ASCII maskiert, gültiges UTF-8 bleibt, kaputte Folgen (abgeschnittene Namen) fallen weg
static void textContent(const char *t) {
  while (*t) {
    const uint8_t c = (uint8_t)*t;
    if (c < 0x80) { jsonChar(*t++); continue; }
    const int k = (c >= 0xF0 && c < 0xF8) ? 3 : (c >= 0xE0) && (c < 0xF0) ? 2 : (c >= 0xC2 && c < 0xE0) ? 1 : -1;
    bool ok = k > 0;
    for (int j = 1; ok && j <= k; j++) ok = ((uint8_t)t[j] & 0xC0) == 0x80;
    if (ok) { jsonText(t, (size_t)k + 1); t += k + 1; }
    else t++;
  }
}

static void textField(const char *name, const char *t, bool comma = true) {
  jsonf("\"%s\":\"", name);
  textContent(t);
  jsonf("\"%s", comma ? "," : "");
}

// N je Count (NaN ohne Faktor)
static double newtonsPerCount() {
  const double absFactor = fabs((double)cfg.factor);
  return absFactor > 0.0 ? N_PER_GRAM / absFactor : NAN;
}

static const char *sensorText(uint8_t s) {
  return s == 0 ? "ok" : s == 1 ? "uebersteuert" : "eingefroren";
}

static const char *statusText(uint8_t s) {
  return s == PRESS_OK ? "OK" : s == PRESS_APPROACH_FORCE ? "Kraft im Eilgang" : s == PRESS_DELETED ? "geloescht"
                                                                                                  : "Abbruch";
}

static bool driveMoving() { return pressRunning() || drive::busy(); }

// ----- Antworten -----
static void sendError(int code, const char *text, int http = 200) {
  char buf[200];
  snprintf(buf, sizeof(buf), "{\"jsonrpc\":\"2.0\",\"id\":%s,\"error\":{\"code\":%d,\"message\":\"%s\"}}", idText, code,
           text);
  srv->sendHeader("Cache-Control", "no-store");
  srv->send(http, "application/json", buf);
}

static void resultStart() {
  jsonStart("application/json");
  jsonf("{\"jsonrpc\":\"2.0\",\"id\":%s,\"result\":", idText);
}

static void resultEnd() {
  jsonEscaping(false);
  jsonf("}");
  jsonEnd();
}

// Ergebnis eines Werkzeugs: ein Textinhalt mit dem JSON dazwischen
static void toolStart() {
  resultStart();
  jsonf("{\"content\":[{\"type\":\"text\",\"text\":\"");
  jsonEscaping(true);
}

static void toolEnd() {
  jsonEscaping(false);
  jsonf("\"}],\"isError\":false}");
  resultEnd();
}

// Fehler bei der Ausführung (MCP: als Ergebnis mit isError, damit der Agent den Text sieht); text ASCII ohne "
static void toolError(const char *text) {
  resultStart();
  jsonf("{\"content\":[{\"type\":\"text\",\"text\":\"%s\"}],\"isError\":true}", text);
  resultEnd();
}

// ----- Argumente -----
static JsonSpan arguments;               // params.arguments (leer, wenn keine)

// Ganzzahl-Argument; fehlt -> std. false: vorhanden, aber keine Zahl oder außerhalb [min, max]
static bool argNumber(const char *name, long defaultVal, long min, long max, long &value) {
  JsonSpan v;
  value = defaultVal;
  if (!jsonread::field(arguments, name, v) || jsonread::kind(v) == 'n') return true;   // fehlt bzw. null
  double d;
  if (!jsonread::asNumber(v, d) || d != floor(d) || d < (double)min || d > (double)max) return false;
  value = (long)d;
  return true;
}

static bool argBool(const char *name, bool defaultVal, bool &value) {
  JsonSpan v;
  value = defaultVal;
  if (!jsonread::field(arguments, name, v) || jsonread::kind(v) == 'n') return true;
  return jsonread::asBool(v, value);
}

// Los aus Argument "los" oder das aktive; 0 = Fehler schon gesendet
static uint16_t argBatch(BatchMeta &m, uint32_t &count) {
  long batch;
  if (!argNumber("los", 0, 1, 65535, batch)) { toolError("Argument los ungueltig"); return 0; }
  if (batch == 0) batch = batchActive();
  if (batch == 0) { toolError("Kein Los angegeben und keines aktiv - Los-id aus lose_auflisten angeben"); return 0; }
  if (!batchReadMeta((uint16_t)batch, m, count)) { toolError("Los nicht gefunden"); return 0; }
  return (uint16_t)batch;
}

// ===========================================================================
// Werkzeuge
// ===========================================================================
static void toolStatus() {
  const drive::Status s = drive::status();
  char reason[80] = "";
  const bool ready = pressReady(reason, sizeof(reason));
  const double spmm = mot.stepsPerMm > 0.0f ? mot.stepsPerMm : NAN;

  toolStart();
  jsonf("{\"zeit_unix\":%lu,\"laufzeit_s\":%lu,\"firmware\":\"%s\",\"firmware_datum\":\"%s\",\"bereit\":%s,",
        (unsigned long)timeNow(), (unsigned long)(millis() / 1000), FW_VERSION, fwDate(), yesNo(ready));
  textField("grund", reason);
  jsonf("\"antrieb\":{\"zustand\":\"%s\",\"beschaeftigt\":%s,\"alarm\":%s,\"referenziert\":%s,\"letzter_stopp\":\"%s\",",
        drive::stateText(s.state), yesNo(drive::busy()), yesNo(s.alarm), yesNo(s.referenced),
        drive::stopText(s.lastStop));
  number("position_mm", s.position / spmm, 3, false);
  jsonf("},");
  number("kraft_N", adsOk ? toGrams(filterMean()) * N_PER_GRAM : NAN, 2);
  jsonf("\"sensor\":\"%s\",\"adc_ok\":%s,\"simulation\":%s,\"auftrag_laeuft\":%s,\"presse_laeuft\":%s,",
        sensorText(s.sensor), yesNo(adsOk), yesNo(motorSimulation()), yesNo(jobRunning()), yesNo(pressRunning()));
  jsonf("\"hub_kalibriert_seit_einschalten\":%s,\"einrichtung\":{\"antrieb_geprueft\":%s,\"fertig\":%s},",
        yesNo(motorEndpointCurrent()), yesNo(cfg.setupFlags & SETUP_DRIVE_CHECKED),
        yesNo(cfg.setupFlags & SETUP_DONE));
  if (batchActive()) {
    const BatchMeta &m = batchActiveMeta();
    jsonf("\"los_aktiv\":{\"id\":%u,", m.id);
    textField("name", m.name);
    jsonf("\"pressen\":%lu},", (unsigned long)batchValidCount(m.id));
  } else {
    jsonf("\"los_aktiv\":null,");
  }
  uint32_t b, g;
  storageUsage(b, g);
  jsonf("\"speicher\":{\"belegt_byte\":%lu,\"gesamt_byte\":%lu},", (unsigned long)b, (unsigned long)g);
  const WifiState ws = wifiStatus();
  jsonf("\"wlan\":{\"name\":\"%s\",\"ip\":\"%s\",\"rssi_dbm\":%ld,\"hotspot\":%s}}", ws.name ? ws.name : "",
        ws.ip.toString().c_str(), ws.rssi, yesNo(ws.hotspot));
  toolEnd();
}

static void toolConfiguration() {
  const double spmm = mot.stepsPerMm > 0.0f ? mot.stepsPerMm : NAN;
  const double uv = ads.microvoltsPerCount();
  const double absFactor = fabs((double)cfg.factor);
  const double N = N_PER_GRAM;

  toolStart();
  jsonf("{\"adc\":{\"takt_hz\":%.0f,\"stufe_sps\":%g,\"rate_sps\":%g,\"pga\":%u,\"uv_pro_count\":%.6g,", (double)ADS_CLOCK_HZ,
        (double)ads.rateName(), (double)ads.sampleRate(), ads.gain(), uv);
  jsonf("\"vref_v\":%.3f,\"erregung_v\":%.2f,\"dauerbetrieb\":%s},", (double)VREF_V, (double)EXCITATION_V,
        yesNo(ads.isContinuous()));

  jsonf("\"waage\":{\"nennlast_N\":%.1f,\"tara_counts\":%.1f,\"faktor_counts_pro_g\":%.5f,\"kalibriert\":%s,",
        RATED_LOAD_G * N, cfg.tare, (double)cfg.factor, yesNo(cfg.calibrated));
  number("empfindlichkeit_mv_v", absFactor * RATED_LOAD_G * uv / 1000.0 / EXCITATION_V, 4);
  number("aufloesung_N_pro_count", newtonsPerCount(), 7);
  jsonf("\"glaettung_ms\":%u,\"glaettung_ist_s\":%.4f,\"warngrenze_N\":%.1f,\"alarmgrenze_N\":%.1f},",
        cfg.filterMs, cfg.filterMs ? filterSeconds() : 0.0, WARN_LIMIT_G * N, ALARM_LIMIT_G * N);

  jsonf("\"antrieb\":{\"schritte_pro_mm\":%.4f,\"v_suche_mm_s\":%.3f,\"v_fahrt_mm_s\":%.3f,\"beschl_mm_s2\":%.1f,",
        (double)mot.stepsPerMm, (double)mot.vSearchMmS, (double)mot.vJogMmS, (double)mot.accMmS2);
  jsonf("\"hub_mm\":%.2f,\"kontakt_N\":%.3f,\"max_kraft_eingestellt_N\":%.1f,\"max_kraft_wirksam_N\":%.1f,",
        (double)mot.strokeMm, mot.contactG * N, mot.maxForceG * N, motorMaxForceG() * N);
  jsonf("\"ueberlauf_schritte\":%ld,\"dir_ab\":%u,\"invertiert\":%u,\"ena_modus\":%u,\"alm_modus\":%u,\"kal_rueck_mm\":%.2f,",
        (long)mot.overSteps, mot.dirDown, mot.inverted, mot.enaMode, mot.almMode, mot.calReturn100 * 0.01);
  number("nachgiebigkeitsausgleich_um_pro_N", motorCompliance(), 3, false);
  jsonf("},");

  jsonf("\"hub_kalibrierung\":{\"gueltig\":%s,\"seit_einschalten\":%s,\"beendet_durch\":\"%s\",", yesNo(mot.calValid),
        yesNo(motorEndpointCurrent()), mot.calReason == 2 ? "Maximalkraft" : mot.calReason == 1 ? "Ueberlauf" : "-");
  number("kontakt_unter_start_mm", mot.calValid ? mot.calDepth / spmm : NAN, 3);
  number("endpunkt_nach_kontakt_mm", mot.calValid ? mot.calEnd / spmm : NAN, 4);
  number("kraft_endpunkt_N", mot.calValid ? mot.calForceG * N : NAN, 1, false);
  jsonf("},");

  jsonf("\"presse\":{\"anfahrt_mm\":%.2f,\"v_press_mm_s\":%.3f,\"halt_ms\":%lu,\"v_anfahrt_mm_s\":%.2f,\"v_rueck_mm_s\":%.2f,",
        (double)pres.approachMm, (double)pres.vPressMmS, (unsigned long)pres.holdMs, (double)pres.vApproachMmS,
        (double)pres.vReturnMmS);
  jsonf("\"pressweg_max_mm\":%.1f,\"kurvenpunkte_max\":%u,\"kraft_aufloesung_kurve_N\":%.3f},", (double)PRESS_PATH_MAX_MM,
        PRESS_POINTS_MAX, (double)FORCE_N_PER_STEP);

  const SimSettings &se = motorSimSettings();
  jsonf("\"simulation\":{\"aktiv\":%s,\"werkzeug_mm\":%.2f,\"weg_mm\":%.2f,\"fmin_N\":%.1f,\"fmax_N\":%.1f,",
        yesNo(motorSimulation()), (double)se.toolMm, (double)se.pathMm, se.fminG * N, se.fmaxG * N);
  jsonf("\"rauschen_N\":%.2f,\"riss_prozent\":%.1f,\"spitze_prozent\":%.1f},", se.noiseG * N,
        (double)se.crackPercent, (double)se.peakPercent);

  // docs/hardware.md, Abschnitt Wägezelle
  jsonf("\"datenblatt_waegezelle\":{\"nennlast_kg\":50,\"empfindlichkeit_mv_v\":\"1.0-2.0\",\"nichtlinearitaet_prozent_fs\":0.5,"
        "\"hysterese_prozent_fs\":0.3,\"wiederholbarkeit_prozent_fs\":0.3,");
  jsonf("\"kriechen_30min_prozent_fs\":0.1,\"tk_nullpunkt_prozent_fs_je_10K\":0.1,\"tk_spanne_prozent_fs_je_10K\":0.1,"
        "\"sichere_ueberlast_prozent_fs\":120,\"bruchlast_prozent_fs\":150}}");
  toolEnd();
}

// Felder einer Rauschmessung (ohne Klammern, ohne Komma am Ende)
static void noiseFields(const NoiseResult &e, double nc) {
  jsonf("\"sps\":%g,\"rate_ist_sps\":%.2f,\"n\":%lu,\"verloren\":%lu,\"uebersteuert\":%s,", (double)e.sps, e.rateActual,
        (unsigned long)e.n, (unsigned long)e.lost, yesNo(e.clip));
  number("sigma_counts", e.sigma, 3);
  number("sigma_N", e.sigma * nc, 5);
  number("sigma_10sps_N", e.sigma10 > 0.0 ? e.sigma10 * nc : NAN, 5);
  number("spitze_spitze_N", (double)(e.maximum - e.minimum) * nc, 4);
  number("enob_bit", e.sigma > 0.0 ? log2(16777216.0 / e.sigma) : NAN, 2);
  number("rauschfrei_bit", e.sigma > 0.0 ? log2(16777216.0 / (6.6 * e.sigma)) : NAN, 2, false);
}

// Steifigkeit (Feld "steifigkeit", mit Komma dahinter). Quelle 1: die gespeicherte Steifigkeitsprüfung der Seite
// Waage & Antrieb (/steif.json, Aufbau README). Quelle 2: die Hub-Kalibrierung, aber nur mit genug Weg und Kraft
// über dem Kontakt - sie fährt meist nur wenige Schritte darüber (mp ueber), dann ist die Sekante
// Kontaktschwelle -> Endpunkt reine Messunsicherheit und wird nicht als Steifigkeit ausgegeben.
static void sendStiffness(bool checkPoints) {
  // --- Prüfung aus /steif.json (der Browser schreibt sie, daher alles Gelesene einzeln prüfen) ---
  char *text = nullptr;
  size_t textN = 0;
  {
    File f = LittleFS.open(STIFF_FILE, "r");
    if (f && f.size() >= 2 && f.size() <= STIFF_MAX) {
      text = (char *)malloc(f.size());
      if (text) textN = f.read((uint8_t *)text, f.size());
    }
    if (f) f.close();
  }
  const JsonSpan root{text, textN};
  JsonSpan result{}, stored{}, v;
  const bool hasCheck = text && jsonread::field(root, "erg", result) && jsonread::kind(result) == '{';
  if (hasCheck) jsonread::field(root, "einst", stored);
  auto value = [](const JsonSpan &obj, const char *name) {
    JsonSpan w;
    double d;
    return (jsonread::field(obj, name, w) && jsonread::asNumber(w, d) && isfinite(d)) ? d : NAN;
  };
  const double kGmm = hasCheck ? value(result, "k_g_mm") : NAN;          // g je mm
  const bool checkOk = isfinite(kGmm) && kGmm > 0.0;
  const double checkNmm = checkOk ? kGmm * N_PER_GRAM : NAN;

  // --- Hub-Kalibrierung ---
  const double spmm = mot.stepsPerMm > 0.0f ? mot.stepsPerMm : NAN;
  const bool calPresent = mot.calValid && mot.calEnd > 0 && isfinite(spmm);
  const double pathMm = calPresent ? mot.calEnd / spmm : NAN;
  const double forceN = calPresent ? mot.calForceG * N_PER_GRAM : NAN;
  const double thresholdN = mot.contactG * N_PER_GRAM;
  const char *calReason = "";
  if (!calPresent)                                                       calReason = "keine Hub-Kalibrierung gespeichert";
  else if (pathMm < STIFF_PATH_MIN_MM)                                calReason = "faehrt zu wenig ueber den Kontakt (mp ueber erhoehen)";
  else if (forceN < STIFF_FORCE_MIN_N || forceN < 10.0 * thresholdN) calReason = "Kraft am Endpunkt zu klein";
  const bool calOk = calReason[0] == '\0';
  const double calNmm = calOk ? forceN / pathMm : NAN;

  const double nmm = checkOk ? checkNmm : calNmm;
  jsonf("\"steifigkeit\":{\"ermittelt\":%s,\"quelle\":%s,\"grund\":\"%s\",", yesNo(checkOk || calOk),
        checkOk ? "\"Steifigkeitspruefung\"" : calOk ? "\"Hub-Kalibrierung\"" : "null",
        (checkOk || calOk) ? "" : "Noch nicht ermittelt: Steifigkeitspruefung auf der Seite Waage & Antrieb ausfuehren");
  number("steifigkeit_N_pro_mm", nmm, 1);
  number("nachgiebigkeit_um_pro_N", 1000.0 / nmm, 4);

  // Prüfung: Kennwerte in N, Messpunkte unverändert (g)
  if (hasCheck) {
    jsonf("\"pruefung\":{\"gueltig\":%s,", yesNo(checkOk));
    const double timestamp = value(root, "zeit");
    if (isfinite(timestamp) && timestamp > 0) jsonf("\"zeit_unix\":%.0f,", timestamp);
    else                            jsonf("\"zeit_unix\":null,");
    number("zielkraft_N", value(stored, "ziel_g") * N_PER_GRAM, 1);
    number("spitzenkraft_N", value(result, "spitze_g") * N_PER_GRAM, 2);
    number("weg_bei_spitze_mm", value(result, "x_spitze_mm"), 4);
    number("steifigkeit_N_pro_mm", checkNmm, 1);
    number("nachgiebigkeit_um_pro_N", 1000.0 / checkNmm, 4);
    number("r2", value(result, "r2"), 6);
    number("linearitaet_prozent", value(result, "lin_prozent"), 3);
    number("hysterese_prozent", value(result, "hyst_prozent"), 3);
    number("nullpunktrueckkehr_N", value(result, "null_g") * N_PER_GRAM, 4);
    number("geraden_nullpunkt_mm", value(result, "x0_mm"), 4);
    number("geradenpunkte", value(result, "n"), 0);
    number("gerade_von_mm", value(result, "xa_mm"), 4);
    number("gerade_bis_mm", value(result, "xb_mm"), 4);
    number("faktor_bei_pruefung", value(stored, "faktor"), 5);
    number("faktor_aktuell", cfg.factor, 5, false);
    if (checkPoints && jsonread::field(root, "punkte", v) && jsonread::kind(v) == '[') {
      jsonf(",\"messpunkte_hinweis\":\"phase null/belasten/entlasten, Weg ab Matrizen-Endpunkt, Kraft und Streuung in g\","
            "\"messpunkte_spalten\":[\"phase\",\"weg_mm\",\"kraft_g\",\"streuung_g\"],\"messpunkte\":");
      jsonText(v.p, v.n);
    }
    jsonf("},");
  } else {
    jsonf("\"pruefung\":null,");
  }
  free(text);

  jsonf("\"hub_kalibrierung\":{\"aussagekraeftig\":%s,\"grund\":\"%s\",\"seit_einschalten\":%s,", yesNo(calOk), calReason,
        yesNo(motorEndpointCurrent()));
  jsonf("\"mindestens\":{\"weg_mm\":%.2f,\"kraft_N\":%.0f},", STIFF_PATH_MIN_MM, STIFF_FORCE_MIN_N);
  number("kontaktschwelle_N", thresholdN, 3);
  number("weg_mm", pathMm, 4);
  number("kraft_N", forceN, 1);
  number("steifigkeit_N_pro_mm", calNmm, 1, false);
  jsonf("}},");
}

static void toolDiagnosis() {
  bool history;
  if (!argBool("verlauf", true, history)) { toolError("Argument verlauf muss true oder false sein"); return; }
  const double nc = newtonsPerCount();
  const drive::Status s = drive::status();
  const bool quiet = !driveMoving() && !jobRunning();
  const uint32_t now = millis();

  toolStart();
  jsonf("{\"antrieb_ruhig_jetzt\":%s,", yesNo(quiet));

  // --- Live-Statistik (livedaten.cpp) ---
  if (webResultId > 0) {
    const NoiseResult &e = webResult;
    jsonf("\"rauschen_live\":{\"fenster_s\":%.2f,", (double)webStatSec);
    noiseFields(e, nc);
    jsonf(",");
    number("sigma_geglaettet_N", webResultSmooth > 0.0 ? webResultSmooth * nc : NAN, 5);
    number("mittel_ueber_tara_N", (e.mean - cfg.tare) * nc, 3, false);
    jsonf("},");
  } else {
    jsonf("\"rauschen_live\":null,");
  }

  // --- letzte Rauschanalyse / letzter Rauschvergleich ---
  NoiseResult r;
  uint32_t tz;
  if (lastNoiseAnalysis(r, tz)) {
    jsonf("\"rauschanalyse\":{\"vor_s\":%lu,", (unsigned long)((now - tz) / 1000));
    noiseFields(r, nc);
    jsonf("},");
  } else {
    jsonf("\"rauschanalyse\":null,");
  }
  const NoiseResult *rv;
  const uint8_t nv = lastNoiseCompare(rv, tz);
  if (nv > 0) {
    jsonf("\"rauschvergleich\":{\"vor_s\":%lu,\"raten\":[", (unsigned long)((now - tz) / 1000));
    for (uint8_t i = 0; i < nv; i++) {
      jsonf("%s{", i ? "," : "");
      noiseFields(rv[i], nc);
      jsonf("}");
    }
    jsonf("]},");
  } else {
    jsonf("\"rauschvergleich\":null,");
  }

  // --- Nullpunkt in Ruhe (nullpunkt.h) ---
  const ZeroHistory &np = zeroHistory();
  const uint16_t n = np.count();
  double sx = 0, sy = 0, sxx = 0, sxy = 0, ymin = INFINITY, ymax = -INFINITY;
  for (uint16_t i = 0; i < n; i++) {
    const ZeroEntry &e = np.entry(i);
    const double x = -(double)(now - e.tMs) / 3600000.0;              // h, negativ = vor jetzt
    const double y = ((double)e.mean - cfg.tare) * nc;
    sx += x; sy += y; sxx += x * x; sxy += x * y;
    if (y < ymin) ymin = y;
    if (y > ymax) ymax = y;
  }
  const double denominator = n * sxx - sx * sx;
  jsonf("\"nullpunkt\":{\"tara_counts\":%.1f,\"intervall_s\":%lu,\"eintraege\":%u,", cfg.tare,
        (unsigned long)(ZeroHistory::SECTION_MS / 1000), n);
  number("aktuell_N", adsOk && quiet ? (filterMean() - cfg.tare) * nc : NAN, 3);
  number("drift_N_pro_h", n >= 3 && denominator > 0.0 ? (n * sxy - sx * sy) / denominator : NAN, 4);
  number("spanne_N", n > 0 ? ymax - ymin : NAN, 4, false);
  if (history) {
    jsonf(",\"verlauf_spalten\":[\"vor_s\",\"mittel_N\",\"sigma_N\",\"ruhe_s\"],\"verlauf\":[");
    for (uint16_t i = 0; i < n; i++) {
      const ZeroEntry &e = np.entry(i);
      jsonf("%s[%lu,%.4f,%.5f,%.1f]", i ? "," : "", (unsigned long)((now - e.tMs) / 1000),
            ((double)e.mean - cfg.tare) * nc, e.sigma100 * 0.01 * nc, e.quietDs * 0.1);
      if ((i & 63) == 63) background();
    }
    jsonf("]");
  }
  jsonf("},");

  sendStiffness(history);

  // --- Datenfluss ---
  jsonf("\"datenfluss\":{\"verlorene_messwerte_gesamt\":%lu,\"ringpuffer_max\":%lu,\"ringpuffer_groesse\":%lu,"
        "\"sensor\":\"%s\"}}",
        (unsigned long)ads.overruns(), (unsigned long)ads.ringMaximum(), (unsigned long)ADS1256::RING_SIZE,
        sensorText(s.sensor));
  toolEnd();
}

static bool listFirst = true;

static void batchEntry(const BatchMeta &m, uint32_t count, void *) {
  jsonf("%s{\"id\":%u,", listFirst ? "" : ",", m.id);
  textField("name", m.name);
  textField("notiz", m.comment);
  jsonf("\"pressen\":%lu,\"erstellt_unix\":%lu,\"aktiv\":%s}", (unsigned long)count, (unsigned long)m.created,
        yesNo(m.id == batchActive()));
  listFirst = false;
}

static void toolBatches() {
  uint32_t b, g;
  storageUsage(b, g);
  toolStart();
  jsonf("{\"aktiv\":%u,\"speicher\":{\"belegt_byte\":%lu,\"gesamt_byte\":%lu},\"lose\":[", batchActive(),
        (unsigned long)b, (unsigned long)g);
  listFirst = true;
  listBatches(batchEntry, nullptr);
  jsonf("]}");
  toolEnd();
}

// Kennwerte einer Pressung als JSON-Objekt (Schlüssel wie im JSON-Export /sitzung/export, Einstellungen flach)
static void pressObject(const PressHeader &k) {
  jsonf("{\"nr\":%lu,\"zeit_unix\":%lu,\"status\":\"%s\",\"endgrund\":\"%s\",\"kontakt\":%u,\"simuliert\":%u,",
        (unsigned long)k.nr, (unsigned long)k.timestamp, statusText(k.status), drive::stopText((drive::StopReason)k.endReason),
        k.contact, k.simulated);
  number("kontaktMm", k.contactMm, 4); number("endMm", k.endMm, 4); number("tiefeMm", k.depthMm, 4);
  number("fmaxN", k.fmaxN, 2); number("fmaxMm", k.fmaxMm, 4); number("fendN", k.fendN, 2); number("fhaltN", k.fholdN, 2);
  number("fmittelN", k.fmeanN, 2); number("fsigmaN", k.fsigmaN, 3); number("fminN", k.fminN, 2);
  number("fspanneN", k.frangeN, 2); number("arbeitJ", k.workJ, 4); number("presszeitS", k.pressTimeS, 3);
  number("zykluszeitS", k.cycleTimeS, 2);
  jsonf("\"proben\":%lu,\"verloren\":%lu,\"punkte\":%u,\"tara\":%.1f,\"faktor\":%.5f,\"sps\":%g,",
        (unsigned long)k.samples, (unsigned long)k.lost, k.points, (double)k.tare, (double)k.factor, (double)k.sps);
  jsonf("\"vPressMmS\":%.3f,\"anfahrtMm\":%.2f,\"haltMs\":%lu}", (double)k.vPressMmS, (double)k.approachMm,
        (unsigned long)k.holdMs);
}

// zusatz.json unverändert (beim Senden maskiert), "{}" ohne Datei
static void sendExtra(uint16_t id) {
  char p[40];
  batchPath(p, sizeof(p), id, "zusatz.json");
  File f = LittleFS.open(p, "r");
  if (!f || f.size() < 2) { if (f) f.close(); jsonf("{}"); return; }
  char buf[256];
  for (;;) {
    const int n = f.read((uint8_t *)buf, sizeof(buf));
    if (n <= 0) break;
    jsonText(buf, (size_t)n);
    background();
  }
  f.close();
}

static void toolBatch() {
  BatchMeta m;
  uint32_t count;
  const uint16_t id = argBatch(m, count);
  if (!id) return;
  long from, max;
  bool extraData;
  if (!argNumber("ab", 1, 1, 0x7FFFFFFFL, from)) { toolError("Argument ab ungueltig (ab 1)"); return; }
  if (!argNumber("max", BATCH_MAX_DEFAULT, 1, BATCH_MAX_LIMIT, max)) { toolError("Argument max ungueltig (1..500)"); return; }
  if (!argBool("zusatz", true, extraData)) { toolError("Argument zusatz muss true oder false sein"); return; }
  if (driveMoving()) { toolError("Antrieb faehrt - nach der Pressung erneut versuchen"); return; }

  toolStart();
  jsonf("{\"los\":{\"id\":%u,", m.id);
  textField("name", m.name);
  textField("notiz", m.comment);
  jsonf("\"erstellt_unix\":%lu,\"aktiv\":%s},\"pressen_gueltig\":%lu,\"nummern_vergeben\":%lu,",
        (unsigned long)m.created, yesNo(id == batchActive()), (unsigned long)batchValidCount(id),
        (unsigned long)count);
  if (extraData) {
    jsonf("\"zusatz\":");
    sendExtra(id);
    jsonf(",");
  }
  jsonf("\"ab\":%ld,\"pressen\":[", from);

  char ix[40];
  batchPath(ix, sizeof(ix), id, "index.bin");
  File f = LittleFS.open(ix, "r");
  uint32_t nextNr = 0;
  if (f && (uint32_t)from <= count && f.seek((uint32_t)(from - 1) * sizeof(PressHeader))) {
    PressHeader k;
    long sent = 0;
    while (f.read((uint8_t *)&k, sizeof(k)) == sizeof(k) && k.magic == PRESS_MAGIC) {
      if (k.status == PRESS_DELETED) continue;
      if (sent == max) { nextNr = k.nr; break; }
      if (sent) jsonf(",");
      pressObject(k);
      if ((++sent & 15) == 0) background();
    }
  }
  if (f) f.close();
  if (nextNr) jsonf("],\"naechste_nr\":%lu}", (unsigned long)nextNr);
  else          jsonf("],\"naechste_nr\":null}");
  toolEnd();
}

static void toolCurve() {
  BatchMeta m;
  uint32_t count;
  const uint16_t id = argBatch(m, count);
  if (!id) return;
  long nr, maxp;
  if (!argNumber("nr", 0, 1, 0x7FFFFFFFL, nr) || nr == 0) { toolError("Argument nr fehlt oder ungueltig (ab 1)"); return; }
  if (!argNumber("max_punkte", CURVE_DEFAULT, 10, PRESS_POINTS_MAX, maxp)) {
    toolError("Argument max_punkte ungueltig (10..1984)");
    return;
  }
  if (driveMoving()) { toolError("Antrieb faehrt - nach der Pressung erneut versuchen"); return; }
  char pf[40];
  pressPath(pf, sizeof(pf), id, (uint32_t)nr);
  File f = LittleFS.open(pf, "r");
  PressHeader k;
  if (!f || f.read((uint8_t *)&k, sizeof(k)) != sizeof(k) || k.magic != PRESS_MAGIC) {
    if (f) f.close();
    toolError("Pressung nicht gefunden (Nummer zu gross oder geloescht)");
    return;
  }
  uint16_t group = (uint16_t)((k.points + maxp - 1) / maxp);   // je so viele gespeicherte Punkte einer
  if (group == 0) group = 1;

  toolStart();
  jsonf("{\"los\":%u,\"pressung\":", id);
  pressObject(k);
  jsonf(",\"gruppe\":%u,\"punkt_mm\":%.5f,\"spalten\":[\"weg_mm\",\"kraft_N\",\"t_ms\"],\"kurve\":[", group,
        (double)k.pointMm * group);
  PressPoint buf[64];
  uint16_t i = 0, inGroup = 0, valid = 0;
  double sumPath = 0.0, sumForce = 0.0;
  uint16_t tLast = 0;
  bool first = true;
  while (i < k.points) {
    const uint16_t mm = (uint16_t)min<uint32_t>(64u, (uint32_t)(k.points - i));
    if ((size_t)f.read((uint8_t *)buf, mm * sizeof(PressPoint)) != mm * sizeof(PressPoint)) break;
    for (uint16_t j = 0; j < mm; j++, i++) {
      const PressPoint &p = buf[j];
      if (p.force != POINT_EMPTY) {
        sumPath += k.startMm + i * k.pointMm;
        sumForce += p.force * FORCE_N_PER_STEP;
        tLast = p.tMs;
        valid++;
      }
      if (++inGroup == group || i + 1 == k.points) {
        if (valid) {
          jsonf("%s[%.4f,%.2f,%u]", first ? "" : ",", sumPath / valid, sumForce / valid, tLast);
          first = false;
        }
        inGroup = valid = 0;
        sumPath = sumForce = 0.0;
      }
    }
    background();
  }
  f.close();
  jsonf("]}");
  toolEnd();
}

struct Tool {
  const char *name;
  void (*fn)();
};
static const Tool TOOL_LIST[] = {
    {"geraet_status", toolStatus},   {"geraet_konfiguration", toolConfiguration}, {"messkette_diagnose", toolDiagnosis},
    {"lose_auflisten", toolBatches},    {"los_uebersicht", toolBatch},                 {"pressung_kurve", toolCurve},
};

// ===========================================================================
// JSON-RPC
// ===========================================================================
static void initialize(const JsonSpan &request) {
  static const char *const PATH[] = {"params", "protocolVersion"};
  JsonSpan v;
  char requested[16] = "";
  if (jsonread::path(request, PATH, 2, v)) jsonread::asText(v, requested, sizeof(requested));
  const char *version = PROTOCOL_DEFAULT;
  for (const char *p : PROTOCOLS)
    if (strcmp(requested, p) == 0) version = p;

  resultStart();
  jsonf("{\"protocolVersion\":\"%s\",\"capabilities\":{\"tools\":{\"listChanged\":false}},", version);
  jsonf("\"serverInfo\":{\"name\":\"opensmartpress\",\"title\":\"OpenSmartPress\",\"version\":\"%s\"},\"instructions\":\"",
        FW_VERSION);
  jsonEscaping(true);
  jsonText(INSTRUCTIONS, sizeof(INSTRUCTIONS) - 1);
  jsonEscaping(false);
  jsonf("\"}");
  resultEnd();
}

static void callTool(const JsonSpan &request) {
  static const char *const PATH_NAME[] = {"params", "name"};
  static const char *const PATH_ARG[] = {"params", "arguments"};
  JsonSpan v;
  char name[32];
  if (!jsonread::path(request, PATH_NAME, 2, v) || !jsonread::asText(v, name, sizeof(name))) {
    sendError(-32602, "params.name fehlt");
    return;
  }
  arguments = JsonSpan{};
  if (jsonread::path(request, PATH_ARG, 2, v)) {
    const char a = jsonread::kind(v);
    if (a == '{') arguments = v;
    else if (a != 'n') { sendError(-32602, "params.arguments muss ein Objekt sein"); return; }
  }
  for (const Tool &w : TOOL_LIST) {
    if (strcmp(name, w.name) == 0) { w.fn(); return; }
  }
  sendError(-32602, "Werkzeug unbekannt (siehe tools/list)");
}

// Origin-Prüfung gegen DNS-Rebinding: ohne Origin (Agent, kein Browser) erlaubt, sonst nur IP, localhost, *.local
static bool originAllowed() {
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
  uint8_t points = 0;
  for (size_t i = 0; i < h.length(); i++) {
    if (h[i] == '.') points++;
    else if (h[i] < '0' || h[i] > '9') return false;
  }
  return points == 3 && h.length() >= 7;
}

static void mcpPost() {
  strcpy(idText, "null");
  if (!originAllowed()) { srv->send(403, "text/plain", "Origin nicht erlaubt"); return; }
  const String &body = srv->arg("plain");
  const JsonSpan request{body.c_str(), body.length()};
  const char kind = jsonread::kind(request);
  if (kind == '[') { sendError(-32600, "Batch-Anfragen werden nicht unterstuetzt"); return; }
  if (kind != '{') { sendError(-32700, "Kein JSON-Objekt", 400); return; }

  JsonSpan v;
  const bool hasId = jsonread::field(request, "id", v) && jsonread::kind(v) != 'n';
  if (!hasId) {                                          // Benachrichtigung oder Antwort an uns: nichts zu tun
    srv->send(202, "text/plain", "");
    return;
  }
  const char ia = jsonread::kind(v);
  if (v.n >= sizeof(idText) || !(ia == '"' || ia == '-' || (ia >= '0' && ia <= '9'))) {
    sendError(-32600, "id muss Zahl oder Text sein");
    return;
  }
  memcpy(idText, v.p, v.n);
  idText[v.n] = '\0';

  char methodName[40];
  if (!jsonread::field(request, "method", v) || !jsonread::asText(v, methodName, sizeof(methodName))) {
    sendError(-32600, "method fehlt");
    return;
  }
  if (strcmp(methodName, "initialize") == 0) {
    initialize(request);
  } else if (strcmp(methodName, "ping") == 0) {
    resultStart();
    jsonf("{}");
    resultEnd();
  } else if (strcmp(methodName, "tools/list") == 0) {
    resultStart();
    jsonText(TOOLS, sizeof(TOOLS) - 1);
    resultEnd();
  } else if (strcmp(methodName, "tools/call") == 0) {
    callTool(request);
  } else {
    sendError(-32601, "Methode nicht unterstuetzt");
  }
}

static void mcpNotAllowed() {
  srv->sendHeader("Allow", "POST");
  srv->send(405, "text/plain", "MCP: nur POST (kein Ereignisstrom)");
}

void mcpWebRoutes() {
  srv = &webServer();
  srv->on("/mcp", HTTP_POST, mcpPost);
  srv->on("/mcp", HTTP_GET, mcpNotAllowed);
  srv->on("/mcp", HTTP_DELETE, mcpNotAllowed);
}
