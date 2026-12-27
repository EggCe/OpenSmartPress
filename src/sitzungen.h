/*
 * sitzungen.h - Sitzungen und Pressungen im Flash (LittleFS, nur Kern 0)
 *
 * Aufbau im Dateisystem:
 *   /aktiv              Nummer der aktiven Sitzung (Text)
 *   /s/<id>/meta.bin    BatchMeta
 *   /s/<id>/index.bin   PressHeader je Pressung, hintereinander (schnelle Übersicht)
 *   /s/<id>/pNNNN.bin   PressHeader + Punkte einer Pressung (<= 8 KB = zwei Flash-Blöcke)
 *   /s/<id>/import.lauf nur während eines Imports (Archiv .wza); steht sie beim Start noch da, wird der Ordner entfernt
 *   /s/<id>/zusatz.json Daten der Pressseite (Ladedaten, Sortierung, je Pressung Hülse/v0/CBTO), JSON-Objekt
 *                       <= BATCH_EXTRA_MAX Byte; der Pico speichert es unverändert (nur Rahmen { } geprüft)
 *   /steif.json         letzte Steifigkeitsprüfung (Seite Waage & Antrieb), JSON-Objekt <= STIFF_MAX Byte, unverändert
 *                       gespeichert (Aufbau: README, Abschnitt Steifigkeitsprüfung); liest die MCP-Diagnose
 *
 * Gelöschte Pressung: der Indexeintrag bleibt als Grabstein (status = PRESS_DELETED, punkte = 0), die
 * Datei pNNNN.bin wird entfernt. So bleibt Eintrag i = Pressung i+1, Nummern werden nie neu vergeben
 * (neue Nummer = Anzahl der Einträge + 1), und Seite/Export überspringen den Eintrag.
 *
 * Flash schreiben hält Kern 1 an (ADC-Interrupt und Schrittzählung!). Alle
 * schreibenden Funktionen verweigern daher, solange der Antrieb fährt.
 *
 * Binärformat (little-endian) wird von der Pressseite (web/seiten/presse.h) per
 * DataView gelesen - Änderungen dort nachziehen und PRESS_VERSION erhöhen.
 */
#pragma once

#include <Arduino.h>

constexpr uint16_t PRESS_POINTS_MAX = 1984;     // Kopf + Punkte passen in zwei 4-KB-Blöcke (128 + 1984 * 4 = 8064 Byte)
constexpr float    FORCE_N_PER_STEP = 0.02f;    // Auflösung der gespeicherten Kurve
constexpr int16_t  POINT_EMPTY        = INT16_MIN; // Wegabschnitt ohne Messwert
constexpr uint32_t PRESS_MAGIC       = 0x314B5250UL;   // "PRK1"
constexpr uint16_t PRESS_VERSION     = 1;
constexpr size_t   BATCH_EXTRA_MAX = 16384;   // zusatz.json; die Anfrage liegt beim Empfang zweimal im Heap

enum PressStatus : uint8_t {
  PRESS_OK = 0,           // bis zum Endpunkt bzw. zur Maximalkraft gepresst und zurückgefahren
  PRESS_ABORTED = 1,      // abgebrochen (Stopp, Taster, Alarm, Messwerte)
  PRESS_APPROACH_FORCE = 2, // Maximalkraft schon im Eilgang (Anfahrpunkt zu tief?)
  PRESS_DELETED = 3      // gelöscht: nur noch Grabstein im Index, Kurve entfernt
};

// Kopf einer Pressung (128 Byte). Wege in mm relativ zum Werkzeug-Endpunkt (+ = tiefer).
struct PressHeader {
  uint32_t magic;
  uint16_t version;
  uint16_t points;          // Anzahl Punkte in der Datei
  uint32_t nr;              // laufende Nummer in der Sitzung (ab 1)
  uint32_t timestamp;            // Unix-Zeit (0 = unbekannt)
  uint8_t  endReason;        // antrieb::Stopp beim Ende des Pressens
  uint8_t  status;          // PressStatus
  uint8_t  contact;         // 1 = Kontakt erkannt
  uint8_t  simulated;       // 1 = Simulation ohne Motor (Kraft berechnet)
  float    startMm;         // Weg von Punkt 0 (Mitte des Abschnitts)
  float    pointMm;         // Weg je Punkt
  float    contactMm, endMm, depthMm;
  float    fmaxN, fmaxMm, fendN, fholdN;
  float    fmeanN, fsigmaN, fminN, frangeN;   // ab Kontakt bis Endpunkt
  float    workJ, pressTimeS, cycleTimeS;
  uint32_t samples, lost;
  // Einstellungen beim Pressen
  float    tare, factor, stepsPerMm, sps;
  int32_t  calDepth, calEnd;
  float    vPressMmS, approachMm;
  uint32_t holdMs;
};
static_assert(sizeof(PressHeader) == 128, "PressKopf muss 128 Byte gross sein");
// Diese Lagen liest die Pressseite per DataView (header() in web/seiten/presse.h)
static_assert(offsetof(PressHeader, points) == 6 && offsetof(PressHeader, nr) == 8 &&
              offsetof(PressHeader, timestamp) == 12 && offsetof(PressHeader, endReason) == 16 &&
              offsetof(PressHeader, status) == 17 && offsetof(PressHeader, contact) == 18 &&
              offsetof(PressHeader, simulated) == 19 && offsetof(PressHeader, startMm) == 20 &&
              offsetof(PressHeader, pointMm) == 24 && offsetof(PressHeader, contactMm) == 28 &&
              offsetof(PressHeader, endMm) == 32 && offsetof(PressHeader, depthMm) == 36 &&
              offsetof(PressHeader, fmaxN) == 40 && offsetof(PressHeader, fmaxMm) == 44 &&
              offsetof(PressHeader, fendN) == 48 && offsetof(PressHeader, fholdN) == 52 &&
              offsetof(PressHeader, fmeanN) == 56 && offsetof(PressHeader, fsigmaN) == 60 &&
              offsetof(PressHeader, fminN) == 64 && offsetof(PressHeader, frangeN) == 68 &&
              offsetof(PressHeader, workJ) == 72 && offsetof(PressHeader, pressTimeS) == 76 &&
              offsetof(PressHeader, cycleTimeS) == 80 && offsetof(PressHeader, samples) == 84 &&
              offsetof(PressHeader, lost) == 88 && offsetof(PressHeader, sps) == 104 &&
              offsetof(PressHeader, vPressMmS) == 116 && offsetof(PressHeader, approachMm) == 120 &&
              offsetof(PressHeader, holdMs) == 124,
              "PressKopf-Lagen passen nicht mehr zu kopf() in web/seiten/presse.h");

struct PressPoint {
  int16_t  force;           // in FORCE_N_PER_STEP, POINT_EMPTY = kein Wert
  uint16_t tMs;             // Zeit seit Beginn des Pressens
};
static_assert(sizeof(PressPoint) == 4, "PressPunkt muss 4 Byte gross sein");
static_assert(sizeof(PressHeader) + PRESS_POINTS_MAX * sizeof(PressPoint) <= 8192,
              "Pressdatei muss in zwei 4-KB-Flash-Bloecke passen");

struct BatchMeta {
  uint32_t magic;
  uint16_t version;
  uint16_t id;
  uint32_t created;        // Unix-Zeit (0 = unbekannt)
  char     name[48];
  char     comment[96];
};

// ----- Start, Uhr -----
bool     batchesStart();                      // LittleFS einbinden, aktive Sitzung laden
bool     filesystemOk();                         // LittleFS eingebunden
void     timeSet(uint32_t unix, int32_t tzMinutes);   // vom Browser
uint32_t timeNow();                             // Unix-Zeit, 0 = unbekannt
int32_t  timeZoneMinutes();
void     timeText(uint32_t unix, char *buf, size_t n);  // "2026-11-14 09:30" (Ortszeit) bzw. "-"

// ----- aktive Sitzung -----
uint16_t           batchActive();                // 0 = keine
const BatchMeta &batchActiveMeta();
uint32_t           batchActiveCount();          // Indexeinträge der aktiven Sitzung (inkl. gelöschter)
bool batchSavePress(PressHeader &k, const PressPoint *points, uint16_t n);  // setzt k.nr

// ----- Verwaltung (Rückgabe false: Meldung schon ausgegeben) -----
uint16_t batchNew(const char *name, const char *comment);   // legt an und aktiviert, 0 = Fehler
bool     batchSelect(uint16_t id);
void     batchClose();
bool     batchEdit(uint16_t id, const char *name, const char *comment);
bool     batchDelete(uint16_t id);
bool     batchDeletePress(uint16_t id, uint32_t nr);   // Pressung als gelöscht markieren, Kurve entfernen
uint32_t batchValidCount(uint16_t id);                 // Pressungen ohne die gelöschten
// zusatz.json ersetzen (atomar über zusatz.neu); daten muss ein JSON-Objekt sein, n <= BATCH_EXTRA_MAX
bool     batchWriteExtra(uint16_t id, const char *data, size_t n);
// Ergebnis der Steifigkeitsprüfung (/steif.json) ersetzen, atomar über /steif.neu; daten = JSON-Objekt <= STIFF_MAX
constexpr size_t STIFF_MAX = 12288;               // ca. 200 Messpunkte; die Anfrage liegt beim Empfang zweimal im Heap
constexpr char   STIFF_FILE[] = "/steif.json";
bool     writeStiffness(const char *data, size_t n);
bool     batchReadMeta(uint16_t id, BatchMeta &m, uint32_t &count);   // anzahl = Indexeinträge
// Alle Sitzungen (aufsteigend nach id); anzahl = Pressungen ohne die gelöschten
void     listBatches(void (*cb)(const BatchMeta &m, uint32_t count, void *ctx), void *ctx);
void     storageUsage(uint32_t &used, uint32_t &total);
bool     storageEnoughForPress();
void     batchPath(char *buf, size_t n, uint16_t id, const char *file);   // "/s/0007/<datei>"
void     pressPath(char *buf, size_t n, uint16_t id, uint32_t nr);         // "/s/0007/p0012.bin"
void     batchesInfo();                         // Befehl 'sit'

// ----- Los-Archiv (.wza, Aufbau in archiv.h) -----
// Dateien des Los-Ordners fürs Archiv (meta.bin zuerst); Rückgabe Anzahl, 0 = Sitzung gibt es nicht
uint16_t batchArchiveFiles(uint16_t id, void (*cb)(const char *name, uint32_t size, void *ctx), void *ctx);
// Import stückweise: Start, Daten (false = Fehler, Rest nur noch verwerfen), Ende -> neue Nummer, 0 = Fehler
// (Meldung schon ausgegeben, halber Ordner entfernt). Die alte Nummer wird übernommen, wenn sie frei ist.
bool     batchImportStart();
bool     batchImportData(const uint8_t *p, size_t n);
uint16_t batchImportEnd(bool aborted);
