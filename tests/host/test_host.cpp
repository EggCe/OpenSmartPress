/*
 * test_host.cpp - Tests der hardwareunabhängigen Logik auf dem PC (g++, ohne Arduino)
 *
 * Aufruf: sh tests/host/run.sh   (läuft auch in .github/workflows/firmware.yml)
 *
 * Geprüft: CRC-8/CRC-32, USB-Binärrahmen, Welford-Statistik, SensorWaechter, Los-Archiv (.wza),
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

static int fehler = 0, pruefungen = 0;

#define PRUEFE(bed)                                                        \
  do {                                                                     \
    pruefungen++;                                                          \
    if (!(bed)) {                                                          \
      fehler++;                                                            \
      printf("FEHLER %s:%d: %s\n", __FILE__, __LINE__, #bed);              \
    }                                                                      \
  } while (0)

#define PRUEFE_NAH(a, b, tol) PRUEFE(fabs((double)(a) - (double)(b)) <= (tol))

// ---------------------------------------------------------------------------
static void testCrc() {
  const uint8_t text[] = {'1', '2', '3', '4', '5', '6', '7', '8', '9'};
  crc8Init();
  PRUEFE(crc8(text, sizeof(text)) == 0xF4);                // Prüfwert CRC-8/SMBUS
  PRUEFE(crc32(text, sizeof(text)) == 0xCBF43926UL);       // Prüfwert CRC-32 (IEEE)
  PRUEFE(crc8(text, 0) == 0x00);
  uint32_t c = CRC32_START;                                // stückweise = am Stück
  c = crc32Weiter(c, text, 4);
  c = crc32Weiter(c, text + 4, 5);
  PRUEFE((c ^ CRC32_START) == 0xCBF43926UL);
}

// Gegenstück zu binaerRahmen(): Rahmen prüfen und zerlegen
static bool rahmenLesen(const uint8_t f[8], uint16_t &seq, int32_t &counts) {
  if (f[0] != 0xA5 || f[1] != 0x5A || crc8(&f[2], 5) != f[7]) return false;
  seq = (uint16_t)(f[2] | (f[3] << 8));
  uint32_t c = (uint32_t)f[4] | ((uint32_t)f[5] << 8) | ((uint32_t)f[6] << 16);
  if (c & 0x800000u) c |= 0xFF000000u;
  counts = (int32_t)c;
  return true;
}

static void testRahmen() {
  crc8Init();
  uint8_t f[RAHMEN_LAENGE];
  binaerRahmen(f, 0x00051234UL, -2);
  PRUEFE(f[0] == 0xA5 && f[1] == 0x5A);
  PRUEFE(f[2] == 0x34 && f[3] == 0x12);                    // seq: nur die unteren 16 Bit
  PRUEFE(f[4] == 0xFE && f[5] == 0xFF && f[6] == 0xFF);    // -2 als int24 LE
  PRUEFE(f[7] == crc8(&f[2], 5));

  const int32_t werte[] = {0, 1, -1, 0x7FFFFF, -0x800000, 123456, -654321};
  for (int32_t w : werte) {
    binaerRahmen(f, 777, w);
    uint16_t s = 0;
    int32_t c = 0;
    PRUEFE(rahmenLesen(f, s, c));
    PRUEFE(s == 777 && c == w);
  }
  binaerRahmen(f, 1, 1000);
  f[5] ^= 0x01;                                            // ein gekipptes Bit
  uint16_t s;
  int32_t c;
  PRUEFE(!rahmenLesen(f, s, c));
}

// ---------------------------------------------------------------------------
static void testWelford() {
  Welford w;
  w.reset();
  PRUEFE(w.n == 0 && w.stdAbw() == 0.0);
  const double x[] = {2, 4, 4, 4, 5, 5, 7, 9};             // Mittel 5, Stichproben-sigma sqrt(32/7)
  for (double v : x) w.add(v);
  PRUEFE(w.n == 8);
  PRUEFE_NAH(w.mittel, 5.0, 1e-12);
  PRUEFE_NAH(w.stdAbw(), sqrt(32.0 / 7.0), 1e-12);

  // numerisch stabil bei großem Gleichanteil (typisch: Rohwerte um 8 Mio. Counts)
  Welford g;
  g.reset();
  for (int i = 0; i < 100000; i++) g.add(8000000.0 + ((i & 1) ? 1.0 : -1.0));
  PRUEFE_NAH(g.mittel, 8000000.0, 1e-6);
  PRUEFE_NAH(g.stdAbw(), 1.0, 1e-4);
}

// ---------------------------------------------------------------------------
static void testSensorWaechter() {
  SensorWaechter s;
  s.reset();

  // Rauschen um einen normalen Messwert: nie ein Fehler
  uint32_t z = 12345;
  for (int i = 0; i < 100000; i++) {
    z = z * 1664525u + 1013904223u;
    PRUEFE(s.pruefe(250000 + (int32_t)(z >> 28) - 8) == SensorWaechter::OK);
  }

  // Übersteuerung in beide Richtungen, sofort beim ersten Wert
  s.reset();
  PRUEFE(s.pruefe(SensorWaechter::CLIP_GRENZE - 1) == SensorWaechter::OK);
  PRUEFE(s.pruefe(SensorWaechter::CLIP_GRENZE) == SensorWaechter::UEBERSTEUERT);
  PRUEFE(s.pruefe(0x7FFFFF) == SensorWaechter::UEBERSTEUERT);
  PRUEFE(s.pruefe(-0x800000) == SensorWaechter::UEBERSTEUERT);   // z. B. Aderbruch
  PRUEFE(s.pruefe(-SensorWaechter::CLIP_GRENZE) == SensorWaechter::UEBERSTEUERT);
  PRUEFE(s.pruefe(1000) == SensorWaechter::OK);                  // wieder im Bereich

  // eingefrorener Wert: GLEICH_MAX Wiederholungen nach dem ersten Wert
  s.reset();
  PRUEFE(s.pruefe(4711) == SensorWaechter::OK);
  for (int i = 1; i < SensorWaechter::GLEICH_MAX; i++) PRUEFE(s.pruefe(4711) == SensorWaechter::OK);
  PRUEFE(s.pruefe(4711) == SensorWaechter::EINGEFROREN);
  PRUEFE(s.pruefe(4711) == SensorWaechter::EINGEFROREN);         // bleibt, Zähler läuft nicht über
  PRUEFE(s.pruefe(4712) == SensorWaechter::OK);                  // ein anderer Wert hebt auf

  // gleicher Wert am Anschlag: Übersteuerung hat Vorrang
  s.reset();
  for (int i = 0; i < 200; i++) s.pruefe(0x7FFFFF);
  PRUEFE(s.art == SensorWaechter::UEBERSTEUERT);
}

// ---------------------------------------------------------------------------
// Los-Archiv: Ziel sammelt die Dateien
struct TestZiel : ArchivZiel {
  struct Datei { std::string name; std::vector<uint8_t> inhalt; bool fertig = false; };
  std::vector<Datei> dateien;
  uint16_t id = 0, anzahl = 0;
  uint32_t summe = 0;
  bool ablehnen = false;
  bool kopf(uint16_t i, uint16_t d, uint32_t s) override { id = i; anzahl = d; summe = s; return true; }
  bool beginn(const char *name, uint32_t) override { if (ablehnen) return false; dateien.push_back({name, {}, false}); return true; }
  bool daten(const uint8_t *p, size_t n) override { dateien.back().inhalt.insert(dateien.back().inhalt.end(), p, p + n); return true; }
  bool ende() override { dateien.back().fertig = true; return true; }
};

static void archivDatei(std::vector<uint8_t> &a, const char *name, const std::vector<uint8_t> &inhalt) {
  uint8_t e[ARCHIV_EINTRAG];
  PRUEFE(archivEintragSchreiben(e, name, (uint32_t)inhalt.size()));
  a.insert(a.end(), e, e + ARCHIV_EINTRAG);
  a.insert(a.end(), inhalt.begin(), inhalt.end());
  uint8_t c[4];
  archivU32(c, crc32(inhalt.data(), inhalt.size()));
  a.insert(a.end(), c, c + 4);
}

static std::vector<uint8_t> archivBeispiel() {
  std::vector<uint8_t> meta(156, 0x11), index(3 * 128), leer;
  for (size_t i = 0; i < index.size(); i++) index[i] = (uint8_t)(i * 7);
  std::vector<uint8_t> a(ARCHIV_KOPF);
  archivKopfSchreiben(a.data(), 42, 3, (uint32_t)(meta.size() + index.size()));
  archivDatei(a, "meta.bin", meta);
  archivDatei(a, "index.bin", index);
  archivDatei(a, "zusatz.json", leer);                    // leere Datei ist erlaubt
  return a;
}

static ArchivFehler archivLesen(const std::vector<uint8_t> &a, size_t stueck, TestZiel &z) {
  ArchivLeser l;
  l.start(&z);
  for (size_t i = 0; i < a.size(); i += stueck) {
    if (!l.schreiben(a.data() + i, a.size() - i < stueck ? a.size() - i : stueck)) return l.fehler();
  }
  l.fertig();
  return l.fehler();
}

static void testArchiv() {
  PRUEFE(archivNameOk("meta.bin") && archivNameOk("p0012.bin") && archivNameOk("zusatz.json"));
  PRUEFE(!archivNameOk("") && !archivNameOk("..") && !archivNameOk(".x") && !archivNameOk("a/b") &&
         !archivNameOk("A.bin") && !archivNameOk("sechzehn_zeichen"));

  const std::vector<uint8_t> a = archivBeispiel();
  for (size_t stueck : {(size_t)1, (size_t)3, (size_t)20, (size_t)1436, a.size()}) {   // jede Stückelung
    TestZiel z;
    PRUEFE(archivLesen(a, stueck, z) == ArchivFehler::KEINER);
    PRUEFE(z.id == 42 && z.anzahl == 3 && z.summe == 156 + 384);
    PRUEFE(z.dateien.size() == 3);
    if (z.dateien.size() == 3) {
      PRUEFE(z.dateien[0].name == "meta.bin" && z.dateien[0].inhalt.size() == 156 && z.dateien[0].fertig);
      PRUEFE(z.dateien[1].name == "index.bin" && z.dateien[1].inhalt.size() == 384 && z.dateien[1].inhalt[5] == 35);
      PRUEFE(z.dateien[2].name == "zusatz.json" && z.dateien[2].inhalt.empty() && z.dateien[2].fertig);
    }
  }

  TestZiel z;
  std::vector<uint8_t> b = a;
  b[0] ^= 1;
  PRUEFE(archivLesen(b, 64, z) == ArchivFehler::FORMAT);
  b = a; b[4] = 9;
  PRUEFE(archivLesen(b, 64, z) == ArchivFehler::VERSION);
  b = a; b[ARCHIV_KOPF + ARCHIV_EINTRAG + 10] ^= 0x80;    // ein Bit im Inhalt von meta.bin
  PRUEFE(archivLesen(b, 64, z) == ArchivFehler::PRUEFSUMME);
  b = a; b[ARCHIV_KOPF] = '/';                            // Pfad statt Name
  PRUEFE(archivLesen(b, 64, z) == ArchivFehler::NAME);
  b = a; b.resize(b.size() - 1);                          // abgeschnitten
  PRUEFE(archivLesen(b, 64, z) == ArchivFehler::UNVOLLSTAENDIG);
  b = a; b.push_back(0);
  PRUEFE(archivLesen(b, 64, z) == ArchivFehler::ZU_LANG);
  b = a; archivU32(b.data() + 8, 156 + 384 + 1);          // Kopf verspricht ein Byte mehr
  PRUEFE(archivLesen(b, 64, z) == ArchivFehler::LAENGE);
  b = a; archivU32(b.data() + 8, 100);                    // meta.bin größer als die Summe
  PRUEFE(archivLesen(b, 64, z) == ArchivFehler::LAENGE);
  TestZiel nein;
  nein.ablehnen = true;
  PRUEFE(archivLesen(a, 64, nein) == ArchivFehler::ZIEL);
}

// ---------------------------------------------------------------------------
static void testJsonLesen() {
  const char *t = "{\"jsonrpc\":\"2.0\",\"id\":7,\"method\":\"tools/call\",\"params\":{\"name\":\"pressung_kurve\","
                  "\"arguments\":{\"los\":\"3\",\"nr\":12,\"text\":\"a\\\"b\u00e4\",\"x\":[1,{\"nr\":99}],\"b\":true}}}";
  JsonStelle w{t, strlen(t)}, v;
  char puf[32];
  double x;
  bool b;
  PRUEFE(jsonlesen::feld(w, "method", v) && jsonlesen::alsText(v, puf, sizeof(puf)) && strcmp(puf, "tools/call") == 0);
  PRUEFE(jsonlesen::feld(w, "id", v) && v.n == 1 && v.p[0] == '7');
  const char *p1[] = {"params", "arguments", "nr"};
  PRUEFE(jsonlesen::pfad(w, p1, 3, v) && jsonlesen::alsZahl(v, x) && x == 12.0);   // nicht das "nr" im Array
  const char *p2[] = {"params", "arguments", "los"};
  PRUEFE(jsonlesen::pfad(w, p2, 3, v) && jsonlesen::alsZahl(v, x) && x == 3.0);    // Zahl als Text
  const char *p3[] = {"params", "arguments", "text"};
  PRUEFE(jsonlesen::pfad(w, p3, 3, v) && jsonlesen::alsText(v, puf, sizeof(puf)) && strcmp(puf, "a\"b\xC3\xA4") == 0);
  PRUEFE(!jsonlesen::alsText(v, puf, 4));                                          // zu lang
  const char *p4[] = {"params", "arguments", "b"};
  PRUEFE(jsonlesen::pfad(w, p4, 3, v) && jsonlesen::alsBool(v, b) && b);
  const char *p5[] = {"params", "fehlt"};
  PRUEFE(!jsonlesen::pfad(w, p5, 2, v));
  PRUEFE(jsonlesen::feld(w, "params", v) && jsonlesen::art(v) == '{');
  PRUEFE(!jsonlesen::alsZahl(JsonStelle{"12x", 3}, x));

  // kaputt, abgeschnitten oder sehr tief verschachtelt: nie hinter das Ende lesen, nicht abstürzen
  const char *kaputt[] = {"", "{", "{\"a\"", "{\"a\":", "{\"a\":\"x", "{\"a\":1,", "[1,2]", "{\"a\" 1}", "{\"a\":}"};
  for (const char *k : kaputt) PRUEFE(!jsonlesen::feld(JsonStelle{k, strlen(k)}, "a", v) || v.n > 0);
  PRUEFE(!jsonlesen::feld(JsonStelle{"{\"a\":\"x", 7}, "a", v));
  std::string tief = "{\"a\":";
  for (int i = 0; i < 100000; i++) tief += '[';
  tief += "}";
  PRUEFE(!jsonlesen::feld(JsonStelle{tief.c_str(), tief.size()}, "a", v));
  std::string ok = "{\"z\":";
  for (int i = 0; i < 1000; i++) ok += '[';
  for (int i = 0; i < 1000; i++) ok += ']';
  ok += ",\"a\":5}";
  PRUEFE(jsonlesen::feld(JsonStelle{ok.c_str(), ok.size()}, "a", v) && jsonlesen::alsZahl(v, x) && x == 5.0);
}

// ---------------------------------------------------------------------------
static void testNullpunkt() {
  static NullpunktVerlauf nv;                               // 2,9 KB: nicht auf den Stapel
  nv.reset();
  PRUEFE(nv.anzahl() == 0);
  // 1000 SPS: je ms ein Wert. Abschnitt 1: 2 min Ruhe um 1000 (+-1), nach dem Start 1 s beruhigen
  uint32_t t = 5000;
  for (uint32_t i = 0; i < NullpunktVerlauf::ABSCHNITT_MS; i++, t++) nv.probe(1000 + ((i & 1) ? 1 : -1), t, true);
  // Abschnitt 2: erst 30 s Bewegung mit großer Last, danach Ruhe um 1010 (die erste Sekunde nach der Bewegung zählt nicht)
  for (uint32_t i = 0; i < NullpunktVerlauf::ABSCHNITT_MS; i++, t++) {
    const bool ruhig = i >= 30000;
    const int32_t c = !ruhig ? 500000 : (i < 30500 ? 900000 : 1010);
    nv.probe(c, t, ruhig);
  }
  // Abschnitt 3: nur 1 s Ruhe -> kein Eintrag
  for (uint32_t i = 0; i < NullpunktVerlauf::ABSCHNITT_MS; i++, t++) nv.probe(1000, t, i > 118000);
  nv.probe(1000, t, true);                                  // schließt Abschnitt 3
  PRUEFE(nv.anzahl() == 2);
  const NullpunktEintrag &a = nv.eintrag(0), &b = nv.eintrag(1);
  PRUEFE_NAH(a.mittel, 1000.0, 1e-3);
  PRUEFE_NAH(a.sigma100, 100, 1);                           // sigma 1 Count
  PRUEFE_NAH(a.ruheDs, 1190, 2);                            // 120 s - 1 s Beruhigen
  PRUEFE_NAH(b.mittel, 1010.0, 1e-3);
  PRUEFE(b.sigma100 == 0);
  PRUEFE_NAH(b.ruheDs, 890, 2);                             // 120 - 30 - 1 s
  PRUEFE(b.tMs - a.tMs == NullpunktVerlauf::ABSCHNITT_MS);

  // Ring läuft über: nur die letzten N Einträge, ältester zuerst
  nv.reset();
  t = 0;
  for (uint32_t k = 0; k < NullpunktVerlauf::N + 10u; k++) {
    for (uint32_t i = 0; i < NullpunktVerlauf::ABSCHNITT_MS; i += 10, t += 10) nv.probe((int32_t)k, t, true);
  }
  nv.probe(0, t, true);
  PRUEFE(nv.anzahl() == NullpunktVerlauf::N);
  PRUEFE_NAH(nv.eintrag(0).mittel, 10.0, 1e-3);
  PRUEFE_NAH(nv.eintrag(NullpunktVerlauf::N - 1).mittel, NullpunktVerlauf::N + 9.0, 1e-3);
}

// ---------------------------------------------------------------------------
static void testLastFilter() {
  LastFilter f;
  for (int i = 0; i < 2000; i++) f.neu((8000 - 1000) * 1);   // Rohwert 8000, Tara 1000
  PRUEFE(f.mittel() == 7000);
  PRUEFE_NAH(f.langsam(), 7000, 3);
  f.bezugWechseln(1000, 1, 8000, 1);                        // neue Tara 8000: Last sofort 0
  PRUEFE(f.mittel() == 0);
  PRUEFE_NAH(f.langsam(), 0, 3);
  PRUEFE(f.neu(0) == 0);
  f.bezugWechseln(8000, 1, 7500, -1);                       // Vorzeichen gedreht: (8000 - 7500) * -1
  PRUEFE(f.mittel() == -500);
  PRUEFE_NAH(f.langsam(), -500, 3);
  f.bezugWechseln(7500, -1, 7500, -1);                      // unverändert
  PRUEFE(f.mittel() == -500);
  f.setzen(42);
  PRUEFE(f.mittel() == 42 && f.langsam() == 42);
}

// Drücken wie ausgleichPruefen() in Antrieb.cpp: Ende bei Ziel, Anschlag oder Kurvenende
enum class Ende { KURVE, ZIEL, ANSCHLAG };
struct Druecken { Ende ende; int32_t pos; double kraftN; };
// kraft[i] = N an Position start + i; umN = Nachgiebigkeit, refN = Kraft am kalibrierten Endpunkt
static Druecken druecken(const std::vector<double> &kraft, int32_t start, int32_t kalEnde, double spmm, double umN,
                         double refN) {
  const double cProN = 1190.0;                              // Counts je N (11,67 Counts/g)
  const double sProCount = umN * 1e-3 * spmm / cProN;
  const AnschlagWaechter::Grenze kurz = AnschlagWaechter::grenzeKurz(sProCount, spmm);
  const AnschlagWaechter::Grenze lang = AnschlagWaechter::grenzeLang(sProCount, spmm);
  static AnschlagWaechter w;
  w.start(start - 1);
  for (size_t i = 0; i < kraft.size(); i++) {
    const int32_t p = start + (int32_t)i, m = (int32_t)lround(kraft[i] * cProN);
    const int32_t rest = kalEnde + (int32_t)floor((m - refN * cProN) * sProCount) - p;
    if (rest <= 0) return {Ende::ZIEL, p, kraft[i]};
    if (w.pruefe(p, m, rest, kurz, lang)) return {Ende::ANSCHLAG, p, kraft[i]};
  }
  return {Ende::KURVE, start + (int32_t)kraft.size() - 1, kraft.back()};
}

static void testAnschlag() {
  const double spmm = 800.0;
  // 80 N/mm beim Setzen, ab 0,3 mm Motorweg vor dem ausgeglichenen Ziel Anschlag mit 1/Nachgiebigkeit
  std::vector<double> f;
  double n = 100.0;
  int32_t anschlagBei = 0;
  for (int32_t p = -2000; p < 1500; p++) {
    const double rest = 45 + (n - 20.0) * 2.6e-3 * spmm - p;
    if (!anschlagBei && rest <= 0.3 * spmm) anschlagBei = p;
    n += (anschlagBei ? 1000.0 / 2.6 : 80.0) / spmm;
    f.push_back(n);
  }
  const Druecken d = druecken(f, -2000, 45, spmm, 2.6, 20.0);
  PRUEFE(d.ende == Ende::ANSCHLAG);
  PRUEFE(d.pos > anschlagBei && d.pos <= anschlagBei + 65);  // höchstens das lange Fenster (0,08 mm) später
  // Ohne Anschlag endet es am Ziel
  f.clear();
  n = 100.0;
  for (int32_t p = -2000; p < 1500; p++) { n += 80.0 / spmm; f.push_back(n); }
  PRUEFE(druecken(f, -2000, 45, spmm, 2.6, 20.0).ende == Ende::ZIEL);
  // Fenster bleiben bei jeder Auflösung im Ring
  for (double s : {1.0, 320.0, 800.0, 100000.0})
    PRUEFE(AnschlagWaechter::grenzeLang(1e-3, s).fenster < AnschlagWaechter::N && AnschlagWaechter::grenzeKurz(1e-3, s).fenster >= 2);
}

// 45 echte Pressungen: 14 liefen am Anschlag vorbei bis zur Maximalkraft (50 kg), 31 endeten richtig.
// Die Nachgiebigkeit steht nicht in den Daten; 2,6-2,8 um/N passen zu den aufgezeichneten Endlagen.
class SammelZiel : public ArchivZiel {
 public:
  std::vector<std::pair<std::string, std::string>> dateien;
  bool kopf(uint16_t, uint16_t, uint32_t) override { return true; }
  bool beginn(const char *name, uint32_t) override { dateien.push_back({name, ""}); return true; }
  bool daten(const uint8_t *p, size_t n) override { dateien.back().second.append((const char *)p, n); return true; }
  bool ende() override { return true; }
};

static void testAnschlagAufzeichnung() {
  FILE *fp = fopen("begleiter/beispiel.wza", "rb");
  PRUEFE(fp != nullptr);
  if (!fp) return;
  SammelZiel z;
  ArchivLeser l;
  l.start(&z);
  uint8_t puf[4096];
  for (size_t n; (n = fread(puf, 1, sizeof(puf), fp)) > 0;) l.schreiben(puf, n);
  fclose(fp);
  PRUEFE(l.fertig());
  for (double umN : {2.6, 2.8}) {
    int kraft = 0, richtig = 0;
    for (const auto &d : z.dateien) {
      if (d.first[0] != 'p' || d.second.size() < 128) continue;
      const char *b = d.second.data();
      auto f32 = [&](size_t o) { float v; memcpy(&v, b + o, 4); return (double)v; };
      const double startMm = f32(20), punktMm = f32(24), endMm = f32(32), spmm = f32(100);
      int32_t kalEnde;
      memcpy(&kalEnde, b + 112, 4);
      // Kurve (ein Punkt je 5 Schritte) auf Schritte umrechnen
      std::vector<double> f;
      double alt = 0.0;
      const int32_t je = (int32_t)lround(punktMm * spmm);
      for (size_t o = 128; o + 4 <= d.second.size(); o += 4) {
        int16_t k;
        memcpy(&k, b + o, 2);
        const double neu = k == INT16_MIN ? alt : k * 0.02;
        for (int32_t i = 1; i <= je; i++) f.push_back(alt + (neu - alt) * i / je);
        alt = neu;
      }
      const int32_t start = (int32_t)lround((startMm - 0.5 * punktMm) * spmm);
      const Druecken e = druecken(f, start, kalEnde, spmm, umN, kalEnde / spmm / (umN * 1e-3));
      if (b[16] == 3) {                                     // endete bei der Maximalkraft
        kraft++;
        PRUEFE(e.ende == Ende::ANSCHLAG);
        PRUEFE(e.kraftN < 400.0);
      } else {
        richtig++;
        PRUEFE(e.pos >= (int32_t)lround((endMm - 0.08) * spmm));   // nicht früher als aufgezeichnet
      }
    }
    PRUEFE(kraft == 14 && richtig == 31);
  }
}

int main() {
  testCrc();
  testRahmen();
  testWelford();
  testSensorWaechter();
  testArchiv();
  testJsonLesen();
  testNullpunkt();
  testLastFilter();
  testAnschlag();
  testAnschlagAufzeichnung();
  printf("%d Pruefungen, %d Fehler\n", pruefungen, fehler);
  return fehler ? 1 : 0;
}
