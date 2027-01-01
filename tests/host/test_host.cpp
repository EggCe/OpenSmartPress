/*
 * test_host.cpp - Tests of the hardware-independent logic on a PC (g++, without Arduino)
 *
 * Usage: sh tests/host/run.sh   (also runs in .github/workflows/firmware.yml)
 *
 * Covered: CRC-8/CRC-32, USB binary frame, Welford statistics, SensorGuard, batch archive (.wza),
 * die stop detection (also on the recorded presses from companion/example.wza), load filter,
 * JSON reader of the MCP interface, zero-point history.
 * The folder tests/ is not compiled by the Arduino IDE (only the sketch folder and src/).
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include <string>
#include <vector>

#include "archive.h"
#include "json_reader.h"
#include "zero_point.h"
#include "checksum.h"
#include "frame.h"
#include "welford.h"
#include "drivers/DieStopGuard.h"
#include "drivers/LoadFilter.h"
#include "drivers/SensorGuard.h"

static int error = 0, checks = 0;

#define CHECK(bed)                                                        \
  do {                                                                     \
    checks++;                                                          \
    if (!(bed)) {                                                          \
      error++;                                                            \
      printf("FAILED %s:%d: %s\n", __FILE__, __LINE__, #bed);              \
    }                                                                      \
  } while (0)

#define CHECK_NEAR(a, b, tol) CHECK(fabs((double)(a) - (double)(b)) <= (tol))

// ---------------------------------------------------------------------------
static void testCrc() {
  const uint8_t text[] = {'1', '2', '3', '4', '5', '6', '7', '8', '9'};
  crc8Init();
  CHECK(crc8(text, sizeof(text)) == 0xF4);                // check value CRC-8/SMBUS
  CHECK(crc32(text, sizeof(text)) == 0xCBF43926UL);       // check value CRC-32 (IEEE)
  CHECK(crc8(text, 0) == 0x00);
  uint32_t c = CRC32_START;                                // piecewise = in one go
  c = crc32Update(c, text, 4);
  c = crc32Update(c, text + 4, 5);
  CHECK((c ^ CRC32_START) == 0xCBF43926UL);
}

// Counterpart of binaryFrame(): check and take apart a frame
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
  CHECK(f[2] == 0x34 && f[3] == 0x12);                    // seq: only the lower 16 bits
  CHECK(f[4] == 0xFE && f[5] == 0xFF && f[6] == 0xFF);    // -2 as int24 LE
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
  f[5] ^= 0x01;                                            // one flipped bit
  uint16_t s;
  int32_t c;
  CHECK(!readFrame(f, s, c));
}

// ---------------------------------------------------------------------------
static void testWelford() {
  Welford w;
  w.reset();
  CHECK(w.n == 0 && w.stdDev() == 0.0);
  const double x[] = {2, 4, 4, 4, 5, 5, 7, 9};             // mean 5, sample sigma sqrt(32/7)
  for (double v : x) w.add(v);
  CHECK(w.n == 8);
  CHECK_NEAR(w.mean, 5.0, 1e-12);
  CHECK_NEAR(w.stdDev(), sqrt(32.0 / 7.0), 1e-12);

  // numerically stable with a large offset (typical: raw values around 8 million counts)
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

  // Noise around a normal reading: never a fault
  uint32_t z = 12345;
  for (int i = 0; i < 100000; i++) {
    z = z * 1664525u + 1013904223u;
    CHECK(s.check(250000 + (int32_t)(z >> 28) - 8) == SensorGuard::OK);
  }

  // Clipping in both directions, immediately with the first value
  s.reset();
  CHECK(s.check(SensorGuard::CLIP_LIMIT - 1) == SensorGuard::OK);
  CHECK(s.check(SensorGuard::CLIP_LIMIT) == SensorGuard::CLIPPED);
  CHECK(s.check(0x7FFFFF) == SensorGuard::CLIPPED);
  CHECK(s.check(-0x800000) == SensorGuard::CLIPPED);   // e.g. broken wire
  CHECK(s.check(-SensorGuard::CLIP_LIMIT) == SensorGuard::CLIPPED);
  CHECK(s.check(1000) == SensorGuard::OK);                  // back in range

  // frozen value: SAME_MAX repetitions after the first value
  s.reset();
  CHECK(s.check(4711) == SensorGuard::OK);
  for (int i = 1; i < SensorGuard::SAME_MAX; i++) CHECK(s.check(4711) == SensorGuard::OK);
  CHECK(s.check(4711) == SensorGuard::FROZEN);
  CHECK(s.check(4711) == SensorGuard::FROZEN);         // stays, the counter does not overflow
  CHECK(s.check(4712) == SensorGuard::OK);                  // a different value clears it

  // same value at the limit: clipping has priority
  s.reset();
  for (int i = 0; i < 200; i++) s.check(0x7FFFFF);
  CHECK(s.kind == SensorGuard::CLIPPED);
}

// ---------------------------------------------------------------------------
// Batch archive: the sink collects the files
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
  archiveFile(a, "zusatz.json", skipSpace);                    // an empty file is allowed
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
  for (size_t piece : {(size_t)1, (size_t)3, (size_t)20, (size_t)1436, a.size()}) {   // every chunk size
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
  b = a; b[ARCHIVE_HEADER + ARCHIVE_ENTRY + 10] ^= 0x80;    // one bit in the content of meta.bin
  CHECK(readArchive(b, 64, z) == ArchiveError::CHECKSUM);
  b = a; b[ARCHIVE_HEADER] = '/';                            // path instead of a name
  CHECK(readArchive(b, 64, z) == ArchiveError::NAME);
  b = a; b.resize(b.size() - 1);                          // truncated
  CHECK(readArchive(b, 64, z) == ArchiveError::INCOMPLETE);
  b = a; b.push_back(0);
  CHECK(readArchive(b, 64, z) == ArchiveError::TOO_LONG);
  b = a; archivePutU32(b.data() + 8, 156 + 384 + 1);          // the header promises one byte more
  CHECK(readArchive(b, 64, z) == ArchiveError::LENGTH);
  b = a; archivePutU32(b.data() + 8, 100);                    // meta.bin larger than the sum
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
  CHECK(jsonread::path(w, p1, 3, v) && jsonread::asNumber(v, x) && x == 12.0);   // not the "nr" in the array
  const char *p2[] = {"params", "arguments", "los"};
  CHECK(jsonread::path(w, p2, 3, v) && jsonread::asNumber(v, x) && x == 3.0);    // number as text
  const char *p3[] = {"params", "arguments", "text"};
  CHECK(jsonread::path(w, p3, 3, v) && jsonread::asText(v, buf, sizeof(buf)) && strcmp(buf, "a\"b\xC3\xA4") == 0);
  CHECK(!jsonread::asText(v, buf, 4));                                          // too long
  const char *p4[] = {"params", "arguments", "b"};
  CHECK(jsonread::path(w, p4, 3, v) && jsonread::asBool(v, b) && b);
  const char *p5[] = {"params", "fehlt"};
  CHECK(!jsonread::path(w, p5, 2, v));
  CHECK(jsonread::field(w, "params", v) && jsonread::kind(v) == '{');
  CHECK(!jsonread::asNumber(JsonSpan{"12x", 3}, x));

  // broken, truncated or very deeply nested: never read past the end, do not crash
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
  static ZeroHistory nv;                               // 2.9 KB: not on the stack
  nv.reset();
  CHECK(nv.count() == 0);
  // 1000 SPS: one value per ms. Section 1: 2 min at rest around 1000 (+-1), settle for 1 s after the start
  uint32_t t = 5000;
  for (uint32_t i = 0; i < ZeroHistory::SECTION_MS; i++, t++) nv.sample(1000 + ((i & 1) ? 1 : -1), t, true);
  // Section 2: first 30 s of movement with a large load, then rest around 1010 (the first second after the movement does not count)
  for (uint32_t i = 0; i < ZeroHistory::SECTION_MS; i++, t++) {
    const bool quiet = i >= 30000;
    const int32_t c = !quiet ? 500000 : (i < 30500 ? 900000 : 1010);
    nv.sample(c, t, quiet);
  }
  // Section 3: only 1 s at rest -> no entry
  for (uint32_t i = 0; i < ZeroHistory::SECTION_MS; i++, t++) nv.sample(1000, t, i > 118000);
  nv.sample(1000, t, true);                                  // closes section 3
  CHECK(nv.count() == 2);
  const ZeroEntry &a = nv.entry(0), &b = nv.entry(1);
  CHECK_NEAR(a.mean, 1000.0, 1e-3);
  CHECK_NEAR(a.sigma100, 100, 1);                           // sigma 1 Count
  CHECK_NEAR(a.quietDs, 1190, 2);                            // 120 s - 1 s settling
  CHECK_NEAR(b.mean, 1010.0, 1e-3);
  CHECK(b.sigma100 == 0);
  CHECK_NEAR(b.quietDs, 890, 2);                             // 120 - 30 - 1 s
  CHECK(b.tMs - a.tMs == ZeroHistory::SECTION_MS);

  // Ring overflows: only the last N entries, oldest first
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
  for (int i = 0; i < 2000; i++) f.add((8000 - 1000) * 1);   // raw value 8000, tare 1000
  CHECK(f.mean() == 7000);
  CHECK_NEAR(f.slow(), 7000, 3);
  f.changeReference(1000, 1, 8000, 1);                        // new tare 8000: load immediately 0
  CHECK(f.mean() == 0);
  CHECK_NEAR(f.slow(), 0, 3);
  CHECK(f.add(0) == 0);
  f.changeReference(8000, 1, 7500, -1);                       // sign flipped: (8000 - 7500) * -1
  CHECK(f.mean() == -500);
  CHECK_NEAR(f.slow(), -500, 3);
  f.changeReference(7500, -1, 7500, -1);                      // unchanged
  CHECK(f.mean() == -500);
  f.set(42);
  CHECK(f.mean() == 42 && f.slow() == 42);
}

// Press like checkCompensation() in Drive.cpp: ends at the target, the die stop or the end of the curve
enum class EndKind { CURVE, TARGET, DIE_STOP };
struct PressRun { EndKind end; int32_t pos; double forceN; };
// force[i] = N at position start + i; umN = compliance, refN = force at the calibrated endpoint
static PressRun runPress(const std::vector<double> &force, int32_t start, int32_t calEnd, double spmm, double umN,
                         double refN, double beyondMm = 0.0, double pushN = 0.0) {
  const double countsPerN = 1190.0;                              // counts per N (11.67 counts/g)
  const double stepsPerCountNm = umN * 1e-3 * spmm / countsPerN;
  const DieStopGuard::Limit longLimit = DieStopGuard::limitLong(stepsPerCountNm, spmm);
  static DieStopGuard w;
  w.start(start - 1);
  for (size_t i = 0; i < force.size(); i++) {
    const int32_t p = start + (int32_t)i, m = (int32_t)lround(force[i] * countsPerN);
    const int32_t remaining = calEnd + (int32_t)floor((m - refN * countsPerN) * stepsPerCountNm) - p;
    if (!w.pushing && remaining + (int32_t)lround(beyondMm * spmm) <= 0) return {EndKind::TARGET, p, force[i]};
    if (w.seat(p, m, remaining, longLimit, (int32_t)lround(pushN * countsPerN))) return {EndKind::DIE_STOP, p, force[i]};
  }
  return {EndKind::CURVE, start + (int32_t)force.size() - 1, force.back()};
}

static void testDieStop() {
  const double spmm = 800.0;
  // 80 N/mm while seating, from 0.3 mm motor travel before the compensated target die stop with 1/compliance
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
  CHECK(d.pos > dieStopAt && d.pos <= dieStopAt + 65);  // at most the long window (0.08 mm) later
  // Without a die stop it ends at the target
  f.clear();
  n = 100.0;
  for (int32_t p = -2000; p < 1500; p++) { n += 80.0 / spmm; f.push_back(n); }
  CHECK(runPress(f, -2000, 45, spmm, 2.6, 20.0).end == EndKind::TARGET);
  // Seating until the die stop: a stop 0.2 mm beyond the target is reached, without a stop it ends at the reserve
  f.clear();
  n = 100.0;
  dieStopAt = 0;
  for (int32_t p = -2000; p < 2500; p++) {
    const double remaining = 45 + (n - 20.0) * 2.6e-3 * spmm - p;
    if (!dieStopAt && remaining <= -0.2 * spmm) dieStopAt = p;
    n += (dieStopAt ? 500.0 : 10.0) / spmm;
    f.push_back(n);
  }
  CHECK(runPress(f, -2000, 45, spmm, 2.6, 20.0).end == EndKind::TARGET);
  const PressRun u = runPress(f, -2000, 45, spmm, 2.6, 20.0, 0.5);
  CHECK(u.end == EndKind::DIE_STOP && u.pos > dieStopAt && u.pos <= dieStopAt + 65);
  // Pressing on at the stop: ends 90 N above the detection
  const PressRun v = runPress(f, -2000, 45, spmm, 2.6, 20.0, 0.5, 90.0);
  CHECK(v.end == EndKind::DIE_STOP && fabs(v.forceN - u.forceN - 90.0) < 1.0);
  // Stuck bullet: 40 N steep rise, then it gives way - no stop; the real stop 0.2 mm later counts
  f.assign(1900, 158.0);
  for (int i = 1; i <= 64; i++) f.push_back(158.0 + 40.0 * i / 64);
  for (int i = 1; i <= 160; i++) f.push_back(198.0 - 40.0 * i / 160);
  for (int i = 1; i <= 400; i++) f.push_back(158.0 + 500.0 * i / spmm);
  const PressRun b = runPress(f, -2000, 45, spmm, 3.0, 78.6, 0.5, 90.0);
  CHECK(b.end == EndKind::DIE_STOP && b.pos > 124 && b.forceN > 158.0 + 90.0);
  f.assign(4500, 158.0);
  const PressRun o = runPress(f, -2000, 45, spmm, 2.6, 72.3, 0.5);
  CHECK(o.end == EndKind::TARGET);
  CHECK(o.pos == 45 + (int32_t)floor((158.0 - 72.3) * 2.6e-3 * spmm) + 400);

  // Force ripple while seating (4 N rise over 0.02 mm every 0.1 mm, as recorded on 2026-12-30) is no die stop
  f.clear();
  for (int32_t p = -2000; p < 1500; p++) {
    const int32_t k = (p + 2000) % 80;
    f.push_back(158.0 + (k < 16 ? 4.0 * k / 16 : 4.0 * (80 - k) / 64));
  }
  CHECK(runPress(f, -2000, 45, spmm, 3.0, 72.3).end == EndKind::TARGET);
  // the windows stay within the ring at every resolution
  for (double s : {1.0, 320.0, 800.0, 100000.0})
    CHECK(DieStopGuard::limitLong(1e-3, s).window < DieStopGuard::N && DieStopGuard::limitLong(1e-3, s).window >= 2);
}

// 45 real presses: 14 ran past the die stop up to the maximum force (50 kg), 31 ended correctly.
// The compliance is not in the data; 2.6-2.8 um/N fit the recorded end positions.
class CollectSink : public ArchiveSink {
 public:
  std::vector<std::pair<std::string, std::string>> files;
  bool header(uint16_t, uint16_t, uint32_t) override { return true; }
  bool beginFile(const char *name, uint32_t) override { files.push_back({name, ""}); return true; }
  bool data(const uint8_t *p, size_t n) override { files.back().second.append((const char *)p, n); return true; }
  bool end() override { return true; }
};

static void testDieStopRecorded() {
  FILE *fp = fopen("companion/example.wza", "rb");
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
      // convert the curve (one point per 5 steps) to steps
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
      // Seating until the die stop (reserve 0.5 mm): real stops are found, normal seating raises no false alarm
      const PressRun s = runPress(f, start, calEnd, spmm, umN, 72.3, 0.5);
      CHECK(s.end == (b[16] == 3 ? EndKind::DIE_STOP : EndKind::CURVE));
      const PressRun t = runPress(f, start, calEnd, spmm, umN, 72.3, 0.5, 90.0);   // the same with pressing on
      CHECK(t.end == (b[16] == 3 ? EndKind::DIE_STOP : EndKind::CURVE));
      if (b[16] == 3) CHECK(t.forceN >= s.forceN + 89.0);
      if (b[16] == 3) {                                     // ended at the maximum force
        force++;
        CHECK(e.end == EndKind::DIE_STOP);
        CHECK(e.forceN < 400.0);
      } else {
        correct++;
        CHECK(e.pos >= (int32_t)lround((endMm - 0.08) * spmm));   // not earlier than recorded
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
  printf("%d checks, %d failed\n", checks, error);
  return error ? 1 : 0;
}
