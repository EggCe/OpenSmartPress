/*
 * test_host.cpp - Tests der hardwareunabhängigen Logik auf dem PC (g++, ohne Arduino)
 *
 * Aufruf: sh tests/host/run.sh   (läuft auch in .github/workflows/firmware.yml)
 *
 * Geprüft: CRC-8/CRC-32, USB-Binärrahmen, Welford-Statistik, SensorGuard, Los-Archiv (.wza),
 * Anschlagerkennung (auch an den aufgezeichneten Pressungen aus begleiter/beispiel.wza), Lastfilter,
 * JSON-Leser der MCP-Schnittstelle, Nullpunktverlauf.
 * Der Ordner tests/ wird von der Arduino IDE nicht übersetzt (nur das Sketch-
 * Verzeichnis und src/).
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include <string>
#include <vector>

#include "archiv.h"
#include "jsonlesen.h"
#include "nullpunkt.h"
#include "pruefsumme.h"
#include "rahmen.h"
#include "welford.h"
#include "treiber/AnschlagWaechter.h"
#include "treiber/LastFilter.h"
#include "treiber/SensorWaechter.h"

static int error = 0, checks = 0;

#define CHECK(bed)                                                        \
  do {                                                                     \
    checks++;                                                          \
    if (!(bed)) {                                                          \
      error++;                                                            \
      printf("FEHLER %s:%d: %s\n", __FILE__, __LINE__, #bed);              \
    }                                                                      \
  } while (0)

#define CHECK_NEAR(a, b, tol) CHECK(fabs((double)(a) - (double)(b)) <= (tol))

// ---------------------------------------------------------------------------
static void testCrc() {
  const uint8_t text[] = {'1', '2', '3', '4', '5', '6', '7', '8', '9'};
  crc8Init();
  CHECK(crc8(text, sizeof(text)) == 0xF4);                // Prüfwert CRC-8/SMBUS
  CHECK(crc32(text, sizeof(text)) == 0xCBF43926UL);       // Prüfwert CRC-32 (IEEE)
  CHECK(crc8(text, 0) == 0x00);
  uint32_t c = CRC32_START;                                // stückweise = am Stück
  c = crc32Update(c, text, 4);
  c = crc32Update(c, text + 4, 5);
  CHECK((c ^ CRC32_START) == 0xCBF43926UL);
}

// Gegenstück zu binaryFrame(): Rahmen prüfen und zerlegen
static bool readFrame(const uint8_t f[8], uint16_t &seq, int32_t &counts) {
  if (f[0] != 0xA5 || f[1] != 0x5A || crc8(&f[2], 5) != f[7]) return false;
  seq = (uint16_t)(f[2] | (f[3] << 8));
  uint32_t c = (uint32_t)f[4] | ((uint32_t)f[5] << 8) | ((uint32_t)f[6] << 16);
  if (c & 0x800000u) c |= 0xFF000000u;
  counts = (int32_t)c;
  return true;
}

static void testFrame() {
  crc8Init();
  uint8_t f[FRAME_LENGTH];
  binaryFrame(f, 0x00051234UL, -2);
  CHECK(f[0] == 0xA5 && f[1] == 0x5A);
  CHECK(f[2] == 0x34 && f[3] == 0x12);                    // seq: nur die unteren 16 Bit
  CHECK(f[4] == 0xFE && f[5] == 0xFF && f[6] == 0xFF);    // -2 als int24 LE
  CHECK(f[7] == crc8(&f[2], 5));

  const int32_t values[] = {0, 1, -1, 0x7FFFFF, -0x800000, 123456, -654321};
  for (int32_t w : values) {
    binaryFrame(f, 777, w);
    uint16_t s = 0;
    int32_t c = 0;
    CHECK(readFrame(f, s, c));
    CHECK(s == 777 && c == w);
  }
  binaryFrame(f, 1, 1000);
  f[5] ^= 0x01;                                            // ein gekipptes Bit
  uint16_t s;
  int32_t c;
  CHECK(!readFrame(f, s, c));
}

// ---------------------------------------------------------------------------
static void testWelford() {
  Welford w;
  w.reset();
  CHECK(w.n == 0 && w.stdDev() == 0.0);
  const double x[] = {2, 4, 4, 4, 5, 5, 7, 9};             // Mittel 5, Stichproben-sigma sqrt(32/7)
  for (double v : x) w.add(v);
  CHECK(w.n == 8);
  CHECK_NEAR(w.mean, 5.0, 1e-12);
  CHECK_NEAR(w.stdDev(), sqrt(32.0 / 7.0), 1e-12);

  // numerisch stabil bei großem Gleichanteil (typisch: Rohwerte um 8 Mio. Counts)
  Welford g;
  g.reset();
  for (int i = 0; i < 100000; i++) g.add(8000000.0 + ((i & 1) ? 1.0 : -1.0));
  CHECK_NEAR(g.mean, 8000000.0, 1e-6);
  CHECK_NEAR(g.stdDev(), 1.0, 1e-4);
}

// ---------------------------------------------------------------------------
static void testSensorGuard() {
  SensorGuard s;
  s.reset();

  // Rauschen um einen normalen Messwert: nie ein Fehler
  uint32_t z = 12345;
  for (int i = 0; i < 100000; i++) {
    z = z * 1664525u + 1013904223u;
    CHECK(s.check(250000 + (int32_t)(z >> 28) - 8) == SensorGuard::OK);
  }

  // Übersteuerung in beide Richtungen, sofort beim ersten Wert
  s.reset();
  CHECK(s.check(SensorGuard::CLIP_LIMIT - 1) == SensorGuard::OK);
  CHECK(s.check(SensorGuard::CLIP_LIMIT) == SensorGuard::CLIPPED);
  CHECK(s.check(0x7FFFFF) == SensorGuard::CLIPPED);
  CHECK(s.check(-0x800000) == SensorGuard::CLIPPED);   // z. B. Aderbruch
  CHECK(s.check(-SensorGuard::CLIP_LIMIT) == SensorGuard::CLIPPED);
  CHECK(s.check(1000) == SensorGuard::OK);                  // wieder im Bereich

  // eingefrorener Wert: SAME_MAX Wiederholungen nach dem ersten Wert
  s.reset();
  CHECK(s.check(4711) == SensorGuard::OK);
  for (int i = 1; i < SensorGuard::SAME_MAX; i++) CHECK(s.check(4711) == SensorGuard::OK);
  CHECK(s.check(4711) == SensorGuard::FROZEN);
  CHECK(s.check(4711) == SensorGuard::FROZEN);         // bleibt, Zähler läuft nicht über
  CHECK(s.check(4712) == SensorGuard::OK);                  // ein anderer Wert hebt auf

  // gleicher Wert am Anschlag: Übersteuerung hat Vorrang
  s.reset();
  for (int i = 0; i < 200; i++) s.check(0x7FFFFF);
  CHECK(s.kind == SensorGuard::CLIPPED);
}

// ---------------------------------------------------------------------------
// Los-Archiv: Ziel sammelt die Dateien
struct TestSink : ArchiveSink {
  struct FileEntry { std::string name; std::vector<uint8_t> content; bool done = false; };
  std::vector<FileEntry> files;
  uint16_t id = 0, count = 0;
  uint32_t sum = 0;
  bool reject = false;
  bool header(uint16_t i, uint16_t d, uint32_t s) override { id = i; count = d; sum = s; return true; }
  bool beginFile(const char *name, uint32_t) override { if (reject) return false; files.push_back({name, {}, false}); return true; }
  bool data(const uint8_t *p, size_t n) override { files.back().content.insert(files.back().content.end(), p, p + n); return true; }
  bool end() override { files.back().done = true; return true; }
};

static void archiveFile(std::vector<uint8_t> &a, const char *name, const std::vector<uint8_t> &content) {
  uint8_t e[ARCHIVE_ENTRY];
  CHECK(archiveWriteEntry(e, name, (uint32_t)content.size()));
  a.insert(a.end(), e, e + ARCHIVE_ENTRY);
  a.insert(a.end(), content.begin(), content.end());
  uint8_t c[4];
  archivePutU32(c, crc32(content.data(), content.size()));
  a.insert(a.end(), c, c + 4);
}

static std::vector<uint8_t> sampleArchive() {
  std::vector<uint8_t> meta(156, 0x11), index(3 * 128), skipSpace;
  for (size_t i = 0; i < index.size(); i++) index[i] = (uint8_t)(i * 7);
  std::vector<uint8_t> a(ARCHIVE_HEADER);
  archiveWriteHeader(a.data(), 42, 3, (uint32_t)(meta.size() + index.size()));
  archiveFile(a, "meta.bin", meta);
  archiveFile(a, "index.bin", index);
  archiveFile(a, "zusatz.json", skipSpace);                    // leere Datei ist erlaubt
  return a;
}

static ArchiveError readArchive(const std::vector<uint8_t> &a, size_t piece, TestSink &z) {
  ArchiveReader l;
  l.start(&z);
  for (size_t i = 0; i < a.size(); i += piece) {
    if (!l.write(a.data() + i, a.size() - i < piece ? a.size() - i : piece)) return l.error();
  }
  l.done();
  return l.error();
}

static void testArchive() {
  CHECK(archiveNameOk("meta.bin") && archiveNameOk("p0012.bin") && archiveNameOk("zusatz.json"));
  CHECK(!archiveNameOk("") && !archiveNameOk("..") && !archiveNameOk(".x") && !archiveNameOk("a/b") &&
         !archiveNameOk("A.bin") && !archiveNameOk("sechzehn_zeichen"));

  const std::vector<uint8_t> a = sampleArchive();
  for (size_t piece : {(size_t)1, (size_t)3, (size_t)20, (size_t)1436, a.size()}) {   // jede Stückelung
    TestSink z;
    CHECK(readArchive(a, piece, z) == ArchiveError::NO_ERROR);
    CHECK(z.id == 42 && z.count == 3 && z.sum == 156 + 384);
    CHECK(z.files.size() == 3);
    if (z.files.size() == 3) {
      CHECK(z.files[0].name == "meta.bin" && z.files[0].content.size() == 156 && z.files[0].done);
      CHECK(z.files[1].name == "index.bin" && z.files[1].content.size() == 384 && z.files[1].content[5] == 35);
      CHECK(z.files[2].name == "zusatz.json" && z.files[2].content.empty() && z.files[2].done);
    }
  }

  TestSink z;
  std::vector<uint8_t> b = a;
  b[0] ^= 1;
  CHECK(readArchive(b, 64, z) == ArchiveError::FORMAT);
  b = a; b[4] = 9;
  CHECK(readArchive(b, 64, z) == ArchiveError::VERSION);
  b = a; b[ARCHIVE_HEADER + ARCHIVE_ENTRY + 10] ^= 0x80;    // ein Bit im Inhalt von meta.bin
  CHECK(readArchive(b, 64, z) == ArchiveError::CHECKSUM);
  b = a; b[ARCHIVE_HEADER] = '/';                            // Pfad statt Name
  CHECK(readArchive(b, 64, z) == ArchiveError::NAME);
  b = a; b.resize(b.size() - 1);                          // abgeschnitten
  CHECK(readArchive(b, 64, z) == ArchiveError::INCOMPLETE);
  b = a; b.push_back(0);
  CHECK(readArchive(b, 64, z) == ArchiveError::TOO_LONG);
  b = a; archivePutU32(b.data() + 8, 156 + 384 + 1);          // Kopf verspricht ein Byte mehr
  CHECK(readArchive(b, 64, z) == ArchiveError::LENGTH);
  b = a; archivePutU32(b.data() + 8, 100);                    // meta.bin größer als die Summe
  CHECK(readArchive(b, 64, z) == ArchiveError::LENGTH);
  TestSink refusing;
  refusing.reject = true;
  CHECK(readArchive(a, 64, refusing) == ArchiveError::TARGET);
}

// ---------------------------------------------------------------------------
static void testJsonRead() {
  const char *t = "{\"jsonrpc\":\"2.0\",\"id\":7,\"method\":\"tools/call\",\"params\":{\"name\":\"pressung_kurve\","
                  "\"arguments\":{\"los\":\"3\",\"nr\":12,\"text\":\"a\\\"b\u00e4\",\"x\":[1,{\"nr\":99}],\"b\":true}}}";
  JsonSpan w{t, strlen(t)}, v;
  char buf[32];
  double x;
  bool b;
  CHECK(jsonread::field(w, "method", v) && jsonread::asText(v, buf, sizeof(buf)) && strcmp(buf, "tools/call") == 0);
  CHECK(jsonread::field(w, "id", v) && v.n == 1 && v.p[0] == '7');
  const char *p1[] = {"params", "arguments", "nr"};
  CHECK(jsonread::path(w, p1, 3, v) && jsonread::asNumber(v, x) && x == 12.0);   // nicht das "nr" im Array
  const char *p2[] = {"params", "arguments", "los"};
  CHECK(jsonread::path(w, p2, 3, v) && jsonread::asNumber(v, x) && x == 3.0);    // Zahl als Text
  const char *p3[] = {"params", "arguments", "text"};
  CHECK(jsonread::path(w, p3, 3, v) && jsonread::asText(v, buf, sizeof(buf)) && strcmp(buf, "a\"b\xC3\xA4") == 0);
  CHECK(!jsonread::asText(v, buf, 4));                                          // zu lang
  const char *p4[] = {"params", "arguments", "b"};
  CHECK(jsonread::path(w, p4, 3, v) && jsonread::asBool(v, b) && b);
  const char *p5[] = {"params", "fehlt"};
  CHECK(!jsonread::path(w, p5, 2, v));
  CHECK(jsonread::field(w, "params", v) && jsonread::kind(v) == '{');
  CHECK(!jsonread::asNumber(JsonSpan{"12x", 3}, x));

  // kaputt, abgeschnitten oder sehr tief verschachtelt: nie hinter das Ende lesen, nicht abstürzen
  const char *broken[] = {"", "{", "{\"a\"", "{\"a\":", "{\"a\":\"x", "{\"a\":1,", "[1,2]", "{\"a\" 1}", "{\"a\":}"};
  for (const char *k : broken) CHECK(!jsonread::field(JsonSpan{k, strlen(k)}, "a", v) || v.n > 0);
  CHECK(!jsonread::field(JsonSpan{"{\"a\":\"x", 7}, "a", v));
  std::string deep = "{\"a\":";
  for (int i = 0; i < 100000; i++) deep += '[';
  deep += "}";
  CHECK(!jsonread::field(JsonSpan{deep.c_str(), deep.size()}, "a", v));
  std::string ok = "{\"z\":";
  for (int i = 0; i < 1000; i++) ok += '[';
  for (int i = 0; i < 1000; i++) ok += ']';
  ok += ",\"a\":5}";
  CHECK(jsonread::field(JsonSpan{ok.c_str(), ok.size()}, "a", v) && jsonread::asNumber(v, x) && x == 5.0);
}

// ---------------------------------------------------------------------------
static void testZeroPoint() {
  static ZeroHistory nv;                               // 2,9 KB: nicht auf den Stapel
  nv.reset();
  CHECK(nv.count() == 0);
  // 1000 SPS: je ms ein Wert. Abschnitt 1: 2 min Ruhe um 1000 (+-1), nach dem Start 1 s beruhigen
  uint32_t t = 5000;
  for (uint32_t i = 0; i < ZeroHistory::SECTION_MS; i++, t++) nv.sample(1000 + ((i & 1) ? 1 : -1), t, true);
  // Abschnitt 2: erst 30 s Bewegung mit großer Last, danach Ruhe um 1010 (die erste Sekunde nach der Bewegung zählt nicht)
  for (uint32_t i = 0; i < ZeroHistory::SECTION_MS; i++, t++) {
    const bool quiet = i >= 30000;
    const int32_t c = !quiet ? 500000 : (i < 30500 ? 900000 : 1010);
    nv.sample(c, t, quiet);
  }
  // Abschnitt 3: nur 1 s Ruhe -> kein Eintrag
  for (uint32_t i = 0; i < ZeroHistory::SECTION_MS; i++, t++) nv.sample(1000, t, i > 118000);
  nv.sample(1000, t, true);                                  // schließt Abschnitt 3
  CHECK(nv.count() == 2);
  const ZeroEntry &a = nv.entry(0), &b = nv.entry(1);
  CHECK_NEAR(a.mean, 1000.0, 1e-3);
  CHECK_NEAR(a.sigma100, 100, 1);                           // sigma 1 Count
  CHECK_NEAR(a.quietDs, 1190, 2);                            // 120 s - 1 s Beruhigen
  CHECK_NEAR(b.mean, 1010.0, 1e-3);
  CHECK(b.sigma100 == 0);
  CHECK_NEAR(b.quietDs, 890, 2);                             // 120 - 30 - 1 s
  CHECK(b.tMs - a.tMs == ZeroHistory::SECTION_MS);

  // Ring läuft über: nur die letzten N Einträge, ältester zuerst
  nv.reset();
  t = 0;
  for (uint32_t k = 0; k < ZeroHistory::N + 10u; k++) {
    for (uint32_t i = 0; i < ZeroHistory::SECTION_MS; i += 10, t += 10) nv.sample((int32_t)k, t, true);
  }
  nv.sample(0, t, true);
  CHECK(nv.count() == ZeroHistory::N);
  CHECK_NEAR(nv.entry(0).mean, 10.0, 1e-3);
  CHECK_NEAR(nv.entry(ZeroHistory::N - 1).mean, ZeroHistory::N + 9.0, 1e-3);
}

// ---------------------------------------------------------------------------
static void testLoadFilter() {
  LoadFilter f;
  for (int i = 0; i < 2000; i++) f.newVal((8000 - 1000) * 1);   // Rohwert 8000, Tara 1000
  CHECK(f.mean() == 7000);
  CHECK_NEAR(f.slow(), 7000, 3);
  f.changeReference(1000, 1, 8000, 1);                        // neue Tara 8000: Last sofort 0
  CHECK(f.mean() == 0);
  CHECK_NEAR(f.slow(), 0, 3);
  CHECK(f.newVal(0) == 0);
  f.changeReference(8000, 1, 7500, -1);                       // Vorzeichen gedreht: (8000 - 7500) * -1
  CHECK(f.mean() == -500);
  CHECK_NEAR(f.slow(), -500, 3);
  f.changeReference(7500, -1, 7500, -1);                      // unverändert
  CHECK(f.mean() == -500);
  f.set(42);
  CHECK(f.mean() == 42 && f.slow() == 42);
}

// Drücken wie checkCompensation() in Antrieb.cpp: Ende bei Ziel, Anschlag oder Kurvenende
enum class EndKind { CURVE, TARGET, DIE_STOP };
struct PressRun { EndKind end; int32_t pos; double forceN; };
// kraft[i] = N an Position start + i; umN = Nachgiebigkeit, refN = Kraft am kalibrierten Endpunkt
static PressRun runPress(const std::vector<double> &force, int32_t start, int32_t calEnd, double spmm, double umN,
                         double refN) {
  const double countsPerN = 1190.0;                              // Counts je N (11,67 Counts/g)
  const double stepsPerCountNm = umN * 1e-3 * spmm / countsPerN;
  const DieStopGuard::Limit shortLimit = DieStopGuard::limitShort(stepsPerCountNm, spmm);
  const DieStopGuard::Limit longLimit = DieStopGuard::limitLong(stepsPerCountNm, spmm);
  static DieStopGuard w;
  w.start(start - 1);
  for (size_t i = 0; i < force.size(); i++) {
    const int32_t p = start + (int32_t)i, m = (int32_t)lround(force[i] * countsPerN);
    const int32_t remaining = calEnd + (int32_t)floor((m - refN * countsPerN) * stepsPerCountNm) - p;
    if (remaining <= 0) return {EndKind::TARGET, p, force[i]};
    if (w.check(p, m, remaining, shortLimit, longLimit)) return {EndKind::DIE_STOP, p, force[i]};
  }
  return {EndKind::CURVE, start + (int32_t)force.size() - 1, force.back()};
}

static void testDieStop() {
  const double spmm = 800.0;
  // 80 N/mm beim Setzen, ab 0,3 mm Motorweg vor dem ausgeglichenen Ziel Anschlag mit 1/Nachgiebigkeit
  std::vector<double> f;
  double n = 100.0;
  int32_t dieStopAt = 0;
  for (int32_t p = -2000; p < 1500; p++) {
    const double remaining = 45 + (n - 20.0) * 2.6e-3 * spmm - p;
    if (!dieStopAt && remaining <= 0.3 * spmm) dieStopAt = p;
    n += (dieStopAt ? 1000.0 / 2.6 : 80.0) / spmm;
    f.push_back(n);
  }
  const PressRun d = runPress(f, -2000, 45, spmm, 2.6, 20.0);
  CHECK(d.end == EndKind::DIE_STOP);
  CHECK(d.pos > dieStopAt && d.pos <= dieStopAt + 65);  // höchstens das lange Fenster (0,08 mm) später
  // Ohne Anschlag endet es am Ziel
  f.clear();
  n = 100.0;
  for (int32_t p = -2000; p < 1500; p++) { n += 80.0 / spmm; f.push_back(n); }
  CHECK(runPress(f, -2000, 45, spmm, 2.6, 20.0).end == EndKind::TARGET);
  // Fenster bleiben bei jeder Auflösung im Ring
  for (double s : {1.0, 320.0, 800.0, 100000.0})
    CHECK(DieStopGuard::limitLong(1e-3, s).window < DieStopGuard::N && DieStopGuard::limitShort(1e-3, s).window >= 2);
}

// 45 echte Pressungen: 14 liefen am Anschlag vorbei bis zur Maximalkraft (50 kg), 31 endeten richtig.
// Die Nachgiebigkeit steht nicht in den Daten; 2,6-2,8 um/N passen zu den aufgezeichneten Endlagen.
class CollectSink : public ArchiveSink {
 public:
  std::vector<std::pair<std::string, std::string>> files;
  bool header(uint16_t, uint16_t, uint32_t) override { return true; }
  bool beginFile(const char *name, uint32_t) override { files.push_back({name, ""}); return true; }
  bool data(const uint8_t *p, size_t n) override { files.back().second.append((const char *)p, n); return true; }
  bool end() override { return true; }
};

static void testDieStopRecorded() {
  FILE *fp = fopen("begleiter/beispiel.wza", "rb");
  CHECK(fp != nullptr);
  if (!fp) return;
  CollectSink z;
  ArchiveReader l;
  l.start(&z);
  uint8_t buf[4096];
  for (size_t n; (n = fread(buf, 1, sizeof(buf), fp)) > 0;) l.write(buf, n);
  fclose(fp);
  CHECK(l.done());
  for (double umN : {2.6, 2.8}) {
    int force = 0, correct = 0;
    for (const auto &d : z.files) {
      if (d.first[0] != 'p' || d.second.size() < 128) continue;
      const char *b = d.second.data();
      auto f32 = [&](size_t o) { float v; memcpy(&v, b + o, 4); return (double)v; };
      const double startMm = f32(20), pointMm = f32(24), endMm = f32(32), spmm = f32(100);
      int32_t calEnd;
      memcpy(&calEnd, b + 112, 4);
      // Kurve (ein Punkt je 5 Schritte) auf Schritte umrechnen
      std::vector<double> f;
      double old = 0.0;
      const int32_t per = (int32_t)lround(pointMm * spmm);
      for (size_t o = 128; o + 4 <= d.second.size(); o += 4) {
        int16_t k;
        memcpy(&k, b + o, 2);
        const double newVal = k == INT16_MIN ? old : k * 0.02;
        for (int32_t i = 1; i <= per; i++) f.push_back(old + (newVal - old) * i / per);
        old = newVal;
      }
      const int32_t start = (int32_t)lround((startMm - 0.5 * pointMm) * spmm);
      const PressRun e = runPress(f, start, calEnd, spmm, umN, calEnd / spmm / (umN * 1e-3));
      if (b[16] == 3) {                                     // endete bei der Maximalkraft
        force++;
        CHECK(e.end == EndKind::DIE_STOP);
        CHECK(e.forceN < 400.0);
      } else {
        correct++;
        CHECK(e.pos >= (int32_t)lround((endMm - 0.08) * spmm));   // nicht früher als aufgezeichnet
      }
    }
    CHECK(force == 14 && correct == 31);
  }
}

int main() {
  testCrc();
  testFrame();
  testWelford();
  testSensorGuard();
  testArchive();
  testJsonRead();
  testZeroPoint();
  testLoadFilter();
  testDieStop();
  testDieStopRecorded();
  printf("%d Pruefungen, %d Fehler\n", checks, error);
  return error ? 1 : 0;
}
