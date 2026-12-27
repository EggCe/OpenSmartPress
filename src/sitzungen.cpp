#include "sitzungen.h"

#include <LittleFS.h>
#include <time.h>
#include "archiv.h"
#include "meldung.h"
#include "verarbeitung.h"
#include "watchdog.h"
#include "treiber/Antrieb.h"

static constexpr uint32_t META_MAGIC   = 0x31544953UL;   // "SIT1"
static constexpr uint16_t META_VERSION = 1;
static constexpr uint32_t RESERVE_BYTES = 16384;         // so viel muss für eine weitere Pressung frei bleiben

static bool        fsOk = false;
static uint16_t    activeId = 0;
static BatchMeta activeMeta;
static uint32_t    activeCount = 0;

static uint32_t usedCache = 0, totalCache = 0;   // LittleFS.info() durchläuft das ganze Dateisystem

static uint32_t timeBase = 0;      // Unix-Zeit bei millis() == 0 (0 = unbekannt)
static int32_t  timeZone = 0;       // Minuten östlich von UTC

// ===========================================================================
// Hilfsfunktionen
// ===========================================================================
bool filesystemOk() { return fsOk; }

void batchPath(char *buf, size_t n, uint16_t id, const char *file) {
  snprintf(buf, n, "/s/%04u/%s", id, file);
}

void pressPath(char *buf, size_t n, uint16_t id, uint32_t nr) {
  snprintf(buf, n, "/s/%04u/p%04lu.bin", id, (unsigned long)nr);
}

// Flash schreiben hält Kern 1 an: nur im Stillstand
static bool writeAllowed() {
  if (!fsOk) { msg.println(F("# FEHLER: Dateisystem nicht verfuegbar (Flash-Aufteilung 'FS: 2MB' gewaehlt?).")); return false; }
  if (drive::busy()) { msg.println(F("# Antrieb faehrt - Speichern erst im Stillstand.")); return false; }
  return true;
}

static void updateUsage() {
  usedCache = totalCache = 0;
  if (!fsOk) return;
  FSInfo i;
  if (LittleFS.info(i)) { usedCache = (uint32_t)i.usedBytes; totalCache = (uint32_t)i.totalBytes; }
}

// nach jedem Schreibzugriff: Kern 1 war angehalten; Belegung neu bestimmen
static void afterWrite() {
  watchdogHold();
  updateUsage();
  watchdogHold();
  sampleTimeoutRestart();
}

static void copyText(char *target, size_t n, const char *source) {
  size_t j = 0;
  for (size_t i = 0; source && source[i] && j + 1 < n; i++) {
    const char c = source[i];
    if ((uint8_t)c >= 0x20 && c != '"' && c != '\\' && c != ';') target[j++] = c;   // CSV/JSON-sicher
  }
  target[j] = '\0';
}

static uint32_t pressCount(uint16_t id) {
  char p[32];
  batchPath(p, sizeof(p), id, "index.bin");
  File f = LittleFS.open(p, "r");
  if (!f) return 0;
  const uint32_t n = f.size() / sizeof(PressHeader);
  f.close();
  return n;
}

bool batchReadMeta(uint16_t id, BatchMeta &m, uint32_t &count) {
  if (!fsOk || id == 0) return false;
  char p[32];
  batchPath(p, sizeof(p), id, "meta.bin");
  File f = LittleFS.open(p, "r");
  if (!f) return false;
  const bool ok = f.read((uint8_t *)&m, sizeof(m)) == sizeof(m) && m.magic == META_MAGIC && m.id == id;
  f.close();
  m.name[sizeof(m.name) - 1] = '\0';
  m.comment[sizeof(m.comment) - 1] = '\0';
  count = ok ? pressCount(id) : 0;
  return ok;
}

uint32_t batchValidCount(uint16_t id) {
  if (!fsOk || id == 0) return 0;
  char p[32];
  batchPath(p, sizeof(p), id, "index.bin");
  File f = LittleFS.open(p, "r");
  if (!f) return 0;
  const uint32_t n = f.size() / sizeof(PressHeader);
  uint32_t g = 0;
  for (uint32_t i = 0; i < n; i++) {                   // nur das Statusbyte jedes Eintrags lesen
    uint8_t s;
    if (!f.seek(i * sizeof(PressHeader) + offsetof(PressHeader, status)) || f.read(&s, 1) != 1) break;
    if (s != PRESS_DELETED) g++;
  }
  f.close();
  return g;
}

static bool writeMeta(const BatchMeta &m) {
  char p[32];
  batchPath(p, sizeof(p), m.id, "meta.bin");
  File f = LittleFS.open(p, "w");
  if (!f) return false;
  const bool ok = f.write((const uint8_t *)&m, sizeof(m)) == sizeof(m);
  f.close();
  return ok;
}

static void saveActive() {
  File f = LittleFS.open("/aktiv", "w");
  if (f) { f.printf("%u", activeId); f.close(); }
}

// nächste freie Nummer: eins über der höchsten vorhandenen
static uint16_t nextNumber() {
  uint16_t id = 0;
  Dir d = LittleFS.openDir("/s");
  while (d.next()) {
    const long n = d.fileName().toInt();
    if (n > id && n < 9999) id = (uint16_t)n;
  }
  return (uint16_t)(id + 1);
}

// Ordner /s/<id> mit allen Dateien entfernen
static void removeFolder(uint16_t id) {
  char p[40];
  snprintf(p, sizeof(p), "/s/%04u", id);
  // jeweils den ersten Eintrag löschen und neu öffnen (Löschen während des Durchlaufs kann Einträge überspringen)
  for (uint32_t n = 0; n < 2000; n++) {
    Dir d = LittleFS.openDir(p);
    if (!d.next()) break;
    char f[64];
    snprintf(f, sizeof(f), "%s/%s", p, d.fileName().c_str());
    if (!LittleFS.remove(f)) break;
    if ((n & 15) == 15) afterWrite();         // viele Dateien: Watchdog zwischendurch bedienen
  }
  LittleFS.rmdir(p);
}

static constexpr const char *IMPORT_MARKER = "import.lauf";   // liegt im Ordner, solange ein Import läuft

// Ordner mit Importmarke stammen von einem unterbrochenen Import (meta.bin fehlt dort noch)
static void removeImportLeftovers() {
  uint16_t leftovers[8];
  uint8_t n = 0;
  Dir d = LittleFS.openDir("/s");
  while (d.next() && n < 8) {
    const long id = d.fileName().toInt();
    if (id <= 0 || id >= 10000) continue;
    char p[40];
    batchPath(p, sizeof(p), (uint16_t)id, IMPORT_MARKER);
    if (LittleFS.exists(p)) leftovers[n++] = (uint16_t)id;
  }
  for (uint8_t i = 0; i < n; i++) {
    removeFolder(leftovers[i]);
    msg.printf("# Unterbrochenen Import (Sitzung %u) entfernt.\n", leftovers[i]);
  }
}

// ===========================================================================
// Start, Uhr
// ===========================================================================
bool batchesStart() {
  fsOk = LittleFS.begin();         // formatiert beim ersten Start selbst
  afterWrite();
  if (!fsOk) {
    msg.println(F("# FEHLER: Dateisystem (LittleFS) nicht verfuegbar - Flash-Aufteilung '4MB (Sketch: 2MB, FS: 2MB)' waehlen."));
    return false;
  }
  if (!LittleFS.exists("/s")) LittleFS.mkdir("/s");
  removeImportLeftovers();          // unterbrochener Import (Stromausfall): halben Ordner entfernen
  afterWrite();                 // auch: Belegung bestimmen

  File f = LittleFS.open("/aktiv", "r");
  if (f) {
    const uint16_t id = (uint16_t)f.readString().toInt();
    f.close();
    uint32_t n = 0;
    if (id && batchReadMeta(id, activeMeta, n)) { activeId = id; activeCount = n; }
  }
  uint32_t used = 0, total = 0;
  storageUsage(used, total);
  if (activeId) {
    msg.printf("# Sitzung %u '%s' aktiv (%lu Pressungen). Speicher: %lu von %lu KB belegt.\n", activeId, activeMeta.name,
                (unsigned long)activeCount, (unsigned long)(used / 1024), (unsigned long)(total / 1024));
  } else {
    msg.printf("# Keine aktive Sitzung. Speicher: %lu von %lu KB belegt.\n",
                (unsigned long)(used / 1024), (unsigned long)(total / 1024));
  }
  return true;
}

void timeSet(uint32_t unix, int32_t tzMinutes) {
  if (unix < 1600000000UL) return;                       // offensichtlich ungültig
  timeBase = unix - millis() / 1000;
  if (tzMinutes >= -14 * 60 && tzMinutes <= 14 * 60) timeZone = tzMinutes;
}

uint32_t timeNow() {
  return timeBase ? timeBase + millis() / 1000 : 0;
}

int32_t timeZoneMinutes() { return timeZone; }

void timeText(uint32_t unix, char *buf, size_t n) {
  if (!unix) { snprintf(buf, n, "-"); return; }
  const time_t t = (time_t)unix + (time_t)timeZone * 60;
  struct tm z;
  gmtime_r(&t, &z);
  snprintf(buf, n, "%04d-%02d-%02d %02d:%02d", z.tm_year + 1900, z.tm_mon + 1, z.tm_mday, z.tm_hour, z.tm_min);
}

// ===========================================================================
// Speicher
// ===========================================================================
void storageUsage(uint32_t &used, uint32_t &total) {
  used = usedCache;
  total = totalCache;
}

bool storageEnoughForPress() {
  uint32_t b, g;
  storageUsage(b, g);
  return fsOk && g > b && g - b >= RESERVE_BYTES;
}

// ===========================================================================
// Aktive Sitzung
// ===========================================================================
uint16_t           batchActive()       { return activeId; }
const BatchMeta &batchActiveMeta()   { return activeMeta; }
uint32_t           batchActiveCount() { return activeCount; }

bool batchSavePress(PressHeader &k, const PressPoint *points, uint16_t n) {
  if (!activeId) { msg.println(F("# FEHLER: keine aktive Sitzung - Pressung nicht gespeichert.")); return false; }
  if (!writeAllowed()) return false;
  if (n > PRESS_POINTS_MAX) n = PRESS_POINTS_MAX;
  k.magic   = PRESS_MAGIC;
  k.version = PRESS_VERSION;
  k.points  = n;
  k.nr      = activeCount + 1;

  char p[40];
  pressPath(p, sizeof(p), activeId, k.nr);
  File f = LittleFS.open(p, "w");
  bool ok = f && f.write((const uint8_t *)&k, sizeof(k)) == sizeof(k) &&
            f.write((const uint8_t *)points, n * sizeof(PressPoint)) == n * sizeof(PressPoint);
  if (f) f.close();
  if (ok) {
    batchPath(p, sizeof(p), activeId, "index.bin");
    File ix = LittleFS.open(p, "a");
    ok = ix && ix.write((const uint8_t *)&k, sizeof(k)) == sizeof(k);
    if (ix) ix.close();
  }
  afterWrite();
  if (!ok) {
    msg.println(F("# FEHLER: Pressung konnte nicht gespeichert werden (Speicher voll?)."));
    return false;
  }
  activeCount = k.nr;
  if (!storageEnoughForPress()) {
    msg.println(F("# WARNUNG: Speicher fast voll - Sitzungen exportieren und alte loeschen."));
  }
  return true;
}

// ===========================================================================
// Verwaltung
// ===========================================================================
uint16_t batchNew(const char *name, const char *comment) {
  if (!writeAllowed()) return 0;
  if (!storageEnoughForPress()) { msg.println(F("# Speicher voll - erst alte Sitzungen loeschen.")); return 0; }
  const uint16_t id = nextNumber();

  BatchMeta m;
  memset(&m, 0, sizeof(m));
  m.magic    = META_MAGIC;
  m.version  = META_VERSION;
  m.id       = id;
  m.created = timeNow();
  copyText(m.name, sizeof(m.name), (name && *name) ? name : "Sitzung");
  copyText(m.comment, sizeof(m.comment), comment);

  char p[32];
  snprintf(p, sizeof(p), "/s/%04u", id);
  // Elternordner fehlt (z. B. Dateisystem neu formatiert) oder Ordner existiert schon: kein Fehler
  if (!LittleFS.exists("/s")) LittleFS.mkdir("/s");
  const bool folderOk = LittleFS.mkdir(p) || LittleFS.exists(p);
  const bool ok = folderOk && writeMeta(m);
  if (ok) {
    activeId = id; activeMeta = m; activeCount = 0;
    saveActive();
  }
  afterWrite();
  if (!ok) {
    uint32_t b, g;
    storageUsage(b, g);
    msg.printf("# FEHLER: Sitzung %u konnte nicht angelegt werden (%s). Speicher %lu/%lu KB, freier Heap %lu Byte.\n",
                id, folderOk ? "meta.bin nicht schreibbar" : "Ordner nicht anlegbar", (unsigned long)(b / 1024),
                (unsigned long)(g / 1024), (unsigned long)rp2040.getFreeHeap());
    return 0;
  }
  msg.printf("# Sitzung %u '%s' angelegt und aktiv.\n", id, m.name);
  return id;
}

bool batchSelect(uint16_t id) {
  if (!writeAllowed()) return false;
  BatchMeta m;
  uint32_t n;
  if (!batchReadMeta(id, m, n)) { msg.printf("# Sitzung %u gibt es nicht.\n", id); return false; }
  activeId = id; activeMeta = m; activeCount = n;
  saveActive();
  afterWrite();
  msg.printf("# Sitzung %u '%s' aktiv (%lu Pressungen).\n", id, m.name, (unsigned long)batchValidCount(id));
  return true;
}

void batchClose() {
  if (!activeId || !writeAllowed()) return;
  activeId = 0;
  activeCount = 0;
  LittleFS.remove("/aktiv");
  afterWrite();
  msg.println(F("# Sitzung geschlossen."));
}

bool batchEdit(uint16_t id, const char *name, const char *comment) {
  if (!writeAllowed()) return false;
  BatchMeta m;
  uint32_t n;
  if (!batchReadMeta(id, m, n)) { msg.printf("# Sitzung %u gibt es nicht.\n", id); return false; }
  if (name && *name) copyText(m.name, sizeof(m.name), name);
  if (comment) copyText(m.comment, sizeof(m.comment), comment);
  const bool ok = writeMeta(m);
  afterWrite();
  if (ok && id == activeId) activeMeta = m;
  msg.println(ok ? F("# Sitzung geaendert.") : F("# FEHLER: Sitzung konnte nicht geaendert werden."));
  return ok;
}

bool batchDelete(uint16_t id) {
  if (!writeAllowed()) return false;
  char p[40];
  snprintf(p, sizeof(p), "/s/%04u", id);
  if (!LittleFS.exists(p)) { msg.printf("# Sitzung %u gibt es nicht.\n", id); return false; }
  removeFolder(id);
  if (id == activeId) { activeId = 0; activeCount = 0; LittleFS.remove("/aktiv"); }
  afterWrite();
  msg.printf("# Sitzung %u geloescht.\n", id);
  return true;
}

bool batchDeletePress(uint16_t id, uint32_t nr) {
  if (!writeAllowed()) return false;
  char p[40];
  batchPath(p, sizeof(p), id, "index.bin");
  File ix = LittleFS.open(p, "r+");
  if (!ix) { msg.printf("# Sitzung %u gibt es nicht oder sie hat keine Pressungen.\n", id); return false; }
  const uint32_t n = ix.size() / sizeof(PressHeader);
  PressHeader k;
  int32_t slot = -1;
  auto readEntry = [&](uint32_t i) {
    return ix.seek(i * sizeof(PressHeader)) && ix.read((uint8_t *)&k, sizeof(k)) == sizeof(k) &&
           k.magic == PRESS_MAGIC && k.nr == nr;
  };
  if (nr >= 1 && nr <= n && readEntry(nr - 1)) slot = (int32_t)(nr - 1);   // Normalfall: Eintrag nr-1
  for (uint32_t i = 0; slot < 0 && i < n; i++) if (readEntry(i)) slot = (int32_t)i;
  if (slot < 0 || k.status == PRESS_DELETED) {
    ix.close();
    msg.printf("# Pressung %lu gibt es in Sitzung %u nicht (mehr).\n", (unsigned long)nr, id);
    return false;
  }
  k.status = PRESS_DELETED;                           // Grabstein: Nummer bleibt belegt
  k.points = 0;
  const bool ok = ix.seek((uint32_t)slot * sizeof(PressHeader)) && ix.write((const uint8_t *)&k, sizeof(k)) == sizeof(k);
  ix.close();
  if (ok) {
    pressPath(p, sizeof(p), id, nr);
    LittleFS.remove(p);                                 // Kurve entfernen, gibt den Flash-Block frei
  }
  afterWrite();
  if (ok) msg.printf("# Pressung %lu in Sitzung %u geloescht.\n", (unsigned long)nr, id);
  else    msg.printf("# FEHLER: Pressung %lu konnte nicht geloescht werden.\n", (unsigned long)nr);
  return ok;
}

// JSON-Objekt atomar ersetzen: neu schreiben, Größe zurücklesen, auf ziel umbenennen. Geprüft wird nur der
// Rahmen { ... } und die Größe; was = Name für Meldungen.
static bool writeJsonFile(const char *newVal, const char *target, const char *data, size_t n, size_t max,
                               const char *what) {
  size_t a = 0, e = n;
  while (a < e && (data[a] == ' ' || data[a] == '\n' || data[a] == '\r' || data[a] == '\t')) a++;
  while (e > a && (data[e - 1] == ' ' || data[e - 1] == '\n' || data[e - 1] == '\r' || data[e - 1] == '\t')) e--;
  if (n > max || e - a < 2 || data[a] != '{' || data[e - 1] != '}') {
    msg.printf("# FEHLER: %s ungueltig oder zu gross.\n", what);
    return false;
  }
  if (totalCache && usedCache + n + RESERVE_BYTES > totalCache) {
    msg.printf("# FEHLER: Speicher voll - %s nicht gespeichert.\n", what);
    return false;
  }
  File f = LittleFS.open(newVal, "w");
  bool ok = f && f.write((const uint8_t *)data + a, e - a) == e - a;
  if (f) f.close();
  if (ok) {                                               // zurücklesen: Größe stimmt?
    File r = LittleFS.open(newVal, "r");
    ok = r && r.size() == e - a;
    if (r) r.close();
  }
  ok = ok && LittleFS.rename(newVal, target);                  // ersetzt die alte Datei in einem Schritt
  if (!ok) LittleFS.remove(newVal);
  afterWrite();
  if (!ok) msg.printf("# FEHLER: %s konnten nicht gespeichert werden.\n", what);
  return ok;
}

bool batchWriteExtra(uint16_t id, const char *data, size_t n) {
  if (!writeAllowed()) return false;
  BatchMeta m;
  uint32_t count;
  if (!batchReadMeta(id, m, count)) { msg.printf("# Sitzung %u gibt es nicht.\n", id); return false; }
  char newVal[40], target[40];
  batchPath(newVal, sizeof(newVal), id, "zusatz.neu");
  batchPath(target, sizeof(target), id, "zusatz.json");
  return writeJsonFile(newVal, target, data, n, BATCH_EXTRA_MAX, "Zusatzdaten");
}

bool writeStiffness(const char *data, size_t n) {
  if (!writeAllowed()) return false;
  if (!writeJsonFile("/steif.neu", STIFF_FILE, data, n, STIFF_MAX, "Steifigkeitsdaten")) return false;
  msg.println(F("# Ergebnis der Steifigkeitspruefung gespeichert (/steif.json)."));
  return true;
}

void listBatches(void (*cb)(const BatchMeta &m, uint32_t count, void *ctx), void *ctx) {
  if (!fsOk) return;
  // Nummern einsammeln und sortieren (Verzeichnisreihenfolge ist nicht garantiert)
  static uint16_t ids[256];
  uint16_t count = 0;
  Dir d = LittleFS.openDir("/s");
  while (d.next() && count < 256) {
    const long n = d.fileName().toInt();
    if (n > 0 && n < 10000) ids[count++] = (uint16_t)n;
  }
  for (uint16_t i = 1; i < count; i++) {
    const uint16_t v = ids[i];
    uint16_t j = i;
    while (j > 0 && ids[j - 1] > v) { ids[j] = ids[j - 1]; j--; }
    ids[j] = v;
  }
  for (uint16_t i = 0; i < count; i++) {
    BatchMeta m;
    uint32_t n;
    if (batchReadMeta(ids[i], m, n)) cb(m, batchValidCount(ids[i]), ctx);
  }
}

static void infoLine(const BatchMeta &m, uint32_t count, void *) {
  char t[20];
  timeText(m.created, t, sizeof(t));
  msg.printf("# %c %4u  %-24s %5lu Pressungen  %s\n", m.id == activeId ? '*' : ' ', m.id, m.name,
              (unsigned long)count, t);
}

void batchesInfo() {
  uint32_t b, g;
  storageUsage(b, g);
  msg.printf("# ---------------- Sitzungen (Speicher %lu von %lu KB belegt) ----------------\n",
              (unsigned long)(b / 1024), (unsigned long)(g / 1024));
  listBatches(infoLine, nullptr);
  if (!activeId) msg.println(F("# Keine aktive Sitzung ('sit neu <Name>' oder 'sit wahl <Nr>')."));
}

// ===========================================================================
// Los-Archiv (.wza, archiv.h): Export und Import
// ===========================================================================
uint16_t batchArchiveFiles(uint16_t id, void (*cb)(const char *name, uint32_t size, void *ctx), void *ctx) {
  BatchMeta m;
  uint32_t count;
  if (!batchReadMeta(id, m, count)) return 0;
  uint16_t n = 1;
  cb("meta.bin", sizeof(BatchMeta), ctx);                // zuerst
  char p[40];
  snprintf(p, sizeof(p), "/s/%04u", id);
  Dir d = LittleFS.openDir(p);
  while (d.next()) {
    const String name = d.fileName();
    if (d.isDirectory() || name == "meta.bin" || name == "zusatz.neu" || name == IMPORT_MARKER ||
        !archiveNameOk(name.c_str()))
      continue;
    cb(name.c_str(), (uint32_t)d.fileSize(), ctx);
    n++;
  }
  return n;
}

// Empfänger des Imports: schreibt in einen neuen Ordner (mit Importmarke), meta.bin mit der
// neuen Nummer erst ganz am Ende - bis dahin taucht das Los nirgends auf.
class ImportSink : public ArchiveSink {
 public:
  uint16_t    id = 0;
  bool        metaPresent = false;
  BatchMeta meta;

  void resetAll() {
    id = 0; metaPresent = false; kind = NOTHING;
    if (f) f.close();
  }

  bool header(uint16_t oldId, uint16_t files, uint32_t sum) override {
    const uint64_t needed = (uint64_t)sum + (uint64_t)files * 4096u + RESERVE_BYTES;   // je Datei bis ein Block mehr
    const uint32_t freeBytes = totalCache > usedCache ? totalCache - usedCache : 0;
    if (needed > freeBytes) {
      msg.printf("# FEHLER: Speicher reicht nicht - das Archiv braucht ca. %lu KB, frei sind %lu KB.\n",
                  (unsigned long)(needed / 1024), (unsigned long)(freeBytes / 1024));
      return false;
    }
    char p[40];
    snprintf(p, sizeof(p), "/s/%04u", oldId);
    id = (oldId > 0 && oldId < 9999 && !LittleFS.exists(p)) ? oldId : nextNumber();   // alte Nummer, wenn frei
    snprintf(p, sizeof(p), "/s/%04u", id);
    if (!LittleFS.exists("/s")) LittleFS.mkdir("/s");
    if (!LittleFS.mkdir(p) && !LittleFS.exists(p)) {
      msg.println(F("# FEHLER: Ordner fuer den Import nicht anlegbar."));
      id = 0;
      return false;
    }
    batchPath(p, sizeof(p), id, IMPORT_MARKER);
    File m = LittleFS.open(p, "w");
    const bool ok = (bool)m;
    if (m) m.close();
    written();
    if (!ok) msg.println(F("# FEHLER: Import nicht moeglich (Dateisystem)."));
    return ok;
  }

  bool beginFile(const char *name, uint32_t size) override {
    if (drive::busy()) { msg.println(F("# Antrieb faehrt - Import abgebrochen.")); return false; }
    pos = 0;
    if (strcmp(name, "meta.bin") == 0) {
      if (size != sizeof(BatchMeta)) return wrongSize(name);
      kind = META;
      return true;
    }
    bool ok;
    if (strcmp(name, "index.bin") == 0) {
      ok = size % sizeof(PressHeader) == 0;
    } else if (strcmp(name, "zusatz.json") == 0) {
      ok = size <= BATCH_EXTRA_MAX;
    } else if (isPressFile(name)) {
      ok = size >= sizeof(PressHeader) && (size - sizeof(PressHeader)) % sizeof(PressPoint) == 0 &&
           size <= sizeof(PressHeader) + PRESS_POINTS_MAX * sizeof(PressPoint);
    } else {
      msg.printf("# Import: unbekannte Datei '%s' uebersprungen.\n", name);
      kind = SKIP;
      return true;
    }
    if (!ok) return wrongSize(name);
    char p[40];
    batchPath(p, sizeof(p), id, name);
    f = LittleFS.open(p, "w");
    if (!f) { msg.printf("# FEHLER: %s nicht schreibbar (Speicher voll?).\n", name); return false; }
    kind = FILE_ENTRY;
    return true;
  }

  bool data(const uint8_t *p, size_t n) override {
    if (kind == META) {
      if (pos + n > sizeof(meta)) return false;
      memcpy((uint8_t *)&meta + pos, p, n);
      pos += n;
      return true;
    }
    if (kind != FILE_ENTRY) return true;
    if (drive::busy()) { msg.println(F("# Antrieb faehrt - Import abgebrochen.")); return false; }
    const bool ok = f.write(p, n) == n;
    written();
    if (!ok) msg.println(F("# FEHLER: Schreiben beim Import fehlgeschlagen (Speicher voll?)."));
    return ok;
  }

  bool end() override {
    if (kind == META) metaPresent = true;
    if (kind == FILE_ENTRY) { f.close(); written(); }
    kind = NOTHING;
    return true;
  }

 private:
  enum Kind : uint8_t { NOTHING, META, FILE_ENTRY, SKIP };
  Kind      kind = NOTHING;
  File     f;
  uint32_t pos = 0;

  static bool isPressFile(const char *n) {               // "p0001.bin"
    if (strlen(n) != 9 || n[0] != 'p' || strcmp(n + 5, ".bin") != 0) return false;
    for (int i = 1; i < 5; i++) if (n[i] < '0' || n[i] > '9') return false;
    return true;
  }
  static bool wrongSize(const char *name) {
    msg.printf("# FEHLER: %s im Archiv hat eine unpassende Groesse.\n", name);
    return false;
  }
  static void written() { watchdogHold(); sampleTimeoutRestart(); }   // Flash schreiben hält Kern 1 an
};

static ImportSink  importSink;
static ArchiveReader importReader;
static bool        importActive = false;

bool batchImportStart() {
  if (!writeAllowed()) return false;
  importSink.resetAll();
  importReader.start(&importSink);
  importActive = true;
  return true;
}

bool batchImportData(const uint8_t *p, size_t n) {
  if (!importActive || importReader.error() != ArchiveError::NO_ERROR) return false;   // nach Fehler: Rest verwerfen
  return importReader.write(p, n);
}

uint16_t batchImportEnd(bool aborted) {
  if (!importActive) return 0;
  importActive = false;
  bool ok = !aborted && importReader.done();
  if (aborted) msg.println(F("# Import abgebrochen (Verbindung unterbrochen)."));
  else if (!ok)    msg.printf("# FEHLER: Import - %s.\n", archiveErrorText(importReader.error()));
  const uint16_t id = importSink.id;
  BatchMeta &m = importSink.meta;
  if (ok && (!importSink.metaPresent || m.magic != META_MAGIC || m.version != META_VERSION)) {
    msg.println(F("# FEHLER: Import - meta.bin fehlt oder ist ungueltig."));
    ok = false;
  }
  if (ok) {
    m.id = id;                                             // Nummer auf diesem Pico
    m.name[sizeof(m.name) - 1] = '\0';
    m.comment[sizeof(m.comment) - 1] = '\0';
    char p[40];
    batchPath(p, sizeof(p), id, IMPORT_MARKER);
    ok = writeMeta(m) && LittleFS.remove(p);
    if (!ok) msg.println(F("# FEHLER: Import - meta.bin nicht schreibbar."));
  }
  importSink.resetAll();
  if (!ok && id) removeFolder(id);                      // nichts Halbes stehen lassen
  afterWrite();
  if (!ok) return 0;
  msg.printf("# Sitzung %u '%s' importiert (%lu Pressungen).\n", id, m.name, (unsigned long)batchValidCount(id));
  return id;
}
