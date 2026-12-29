# Begleiter für den Schießstand

*English: [README.md](README.md)*

**Stand: Phasen 1–3 fertig – der Begleiter öffnet Lose offline, hat eine Schießstand-Ansicht fürs Handy und
exportiert die Zusatzdaten. Noch nicht auf einem echten Handy ausprobiert.**

Adresse (nach der ersten Veröffentlichung aus `main`): `https://eggce.github.io/OpenSmartPress/`

Der Begleiter ist eine Web-App fürs Smartphone (Android und iPhone). Ein Los kommt auf dem Handy mit zum
Schießstand; dort lassen sich Kurven und Statistik offline ansehen, je Patrone Geschwindigkeit, Flieger und
Bemerkung eintragen und die Chronographendaten (z. B. Garmin Xero) einlesen. Zu Hause werden die Notizen wieder in
das Los auf dem Pico übernommen.

## Ablauf

```
Zu Hause (WLAN)                  Am Schießstand (offline)            Wieder zu Hause (WLAN)
Handy öffnet die Pressseite →    Begleiter: „Los öffnen“ → .wza      Begleiter: „Zusatzdaten exportieren“
Los → „Archiv“ (.wza)            Kurven, Klassen A/B/Ausschuss,      → batch_NNNN_extra.json
landet auf dem Handy             je Patrone v0, Flieger, Bemerkung,  Pressseite: „Zusatzdaten importieren …“
                                 Chronograph-CSV                     → Dreiwege-Abgleich → Los auf dem Pico
```

Die Pressdaten ändern sich am Schießstand nie, nur die Zusatzdaten (`zusatz.json`) – deshalb geht nur diese zurück.
Ein erneuter Import des ganzen `.wza` würde ein zweites Los anlegen (der Archiv-Import legt immer ein neues an).

## Entscheidungen

- **Web-App (PWA) statt nativer App:** eine Codebasis für Android und iOS, kein App-Store, und die Auswertung der
  Pressseite (`src/web/pages/press.h`) wird wiederverwendet statt neu geschrieben.
- **Bereitgestellt über GitHub Pages, nicht vom Pico:** Offline-Betrieb und Installation brauchen einen sicheren
  Kontext (HTTPS); `http://opensmartpress.local` ist keiner. Die App ist nur statischer Code – die Lose bleiben auf dem
  Handy.
- **Keine direkte Verbindung Begleiter ↔ Pico:** eine HTTPS-Seite darf nicht von `http://` laden (Mixed Content).
  Der Rückweg ist eine Datei, die auf der Pressseite des Pico hochgeladen wird. Robust und ohne zusätzliche
  Firmware-Unterstützung.
- **Wiederverwenden statt neu schreiben:** ein Build-Skript (`tools/build_companion.py`) nimmt HTML/JS aus
  `press.h`, `style.h` und `language.h` und ergänzt eine fetch-Weiche, die `/batches`, `/batch/index`,
  `/batch/press` und `/batch/extra` aus der IndexedDB beantwortet; gerätegebundene Teile (Pressen,
  Einstellungen, Simulation, Protokoll) werden ausgeblendet. `/cmd`, `/press/status`, `/press/raw`, `/time`
  bekommen leere Antworten.

## Android und iPhone

| Thema | Android (Chrome) | iPhone (Safari) | Umsetzung |
|---|---|---|---|
| Installieren | Angebot „App installieren“ | Teilen → „Zum Home-Bildschirm“ | kurzer Hinweis je System in der App |
| Offline | ja | ja (iOS ≥ 11.3) | Service Worker |
| `.wza` öffnen | Dateiauswahl → Downloads | Dateiauswahl → Dateien | kein `accept=".wza"` (iOS graut unbekannte Endungen aus); stattdessen den Kopf prüfen |
| „Teilen → Begleiter“ | möglich (`share_target`, installierte PWA) | nicht unterstützt | optionales Extra; die Dateiauswahl geht überall |
| Export | Download oder Teilen-Menü | Teilen-Menü | `navigator.share({files})`, sonst Download |
| Speicher | bleibt | Safari löscht Website-Daten nach 7 Tagen ohne Nutzung; Apps auf dem Home-Bildschirm nicht | `navigator.storage.persist()`, Hinweis auf iOS ohne Installation; das `.wza` lässt sich jederzeit neu öffnen |

## Zusatzdaten-Datei (Rückweg)

Schreibt der Begleiter, liest „Zusatzdaten importieren …“ in der Los-Liste der Pressseite.
Name: `batch_NNNN_extra.json`. UTF-8-JSON:

```json
{
  "type": "opensmartpress-extra",
  "v": 2,
  "batch": { "id": 7, "created": 1765380000, "name": ".308 Win 175 gr", "n": 42 },
  "exported": 1765466400,
  "base":  { "...": "zusatz.json, wie es im Archiv war" },
  "extra": { "...": "zusatz.json nach dem Schießstand" }
}
```

- `batch`: kennzeichnet das Los. `created` = `BatchMeta::created` (Unix-Zeit, aus `meta.bin` im Archiv;
  `/batches` liefert sie als `et`). Die Pressseite sucht das Los mit dieser Erstellzeit (die Nummer kann sich
  durch einen Archiv-Import geändert haben; bei mehreren Treffern entscheidet der Name); bei `created = 0` (Pico
  hatte keine Uhrzeit) müssen Nummer und Name passen. `n` (Pressungen) ist nur zur Information.
- `base` / `extra`: Format von `zusatz.json` (Ladedaten `lad`, Sortierung `sort`, nächste Hülse `nh`,
  v0-Einheit `ve`, je Pressungsnummer `p` = `{h, v, c, f, b}`, siehe README) und die Schießstanddaten des
  Begleiters: `stand` = `{datum, ort, waffe, dist [m], temp [°C], druck [hPa], wind, notiz, gruppen: [{n, g, b}]}`
  (Gruppe: Patronennummern als Text „1-5,7“, Streukreis [mm] Mitte zu Mitte, Bemerkung). Weitere Schlüssel sind
  erlaubt; die Pressseite erhält unbekannte Schlüssel.
- **Abgleich** (`mergeExtra()` in `press.h`), je Blattfeld (in Objekte wird hineingegangen, Arrays und Werte
  sind Blätter): nur in der Datei geändert → übernommen; nur auf dem Pico oder gar nicht geändert → Pico-Wert
  bleibt; auf beiden Seiten verschieden geändert → Konflikt, der Dialog listet sie auf und fragt, ob Datei oder Pico
  gewinnt. Ein in der Datei entferntes Feld wird auf dem Pico entfernt (wenn dort noch der alte Wert stand).
- Dateien eines älteren Begleiters (`los_NNNN_zusatz.json`, `"typ": "waegezelle-zusatz"`, `"v": 1`) lassen sich weiterhin
  importieren.
- Das Ergebnis muss in `BATCH_EXTRA_MAX` (16 KB) passen; Fotos bleiben deshalb auf dem Handy.

## Dateien und Bauen

| Datei | Zweck |
|---|---|
| `router.js` | wird vor der Pressseite geladen: beantwortet ihre Pico-Anfragen aus der IndexedDB (`wz_begleiter`, je Los ein Datensatz mit dem unveränderten `.wza`), liest das `.wza`, öffnet/ersetzt Lose, exportiert die Zusatzdaten-Datei, meldet den Service Worker an |
| `toolbar.html` | Leiste des Begleiters (Los öffnen, Export, Installieren, Hinweise); wird hinter `<main id="top">` eingesetzt |
| `companion.css` | blendet die gerätegebundenen Teile der Pressseite über ihre ids aus |
| `sw.js` | Service Worker: erst das Netz (höchstens 3 s), sonst der Cache – läuft am Schießstand offline |
| `manifest.webmanifest`, `icon*.svg/png` | installierbare App |
| `example.wza` | Beispiel-Los (Kopie von `tests/ppc2785.wza`): wird einmal geöffnet, solange auf dem Gerät kein Los liegt (localStorage `osp_cmp_example`); gelöscht kommt es nicht wieder |
| `dist/` | Ergebnis des Bauens (nicht in git) |

```
python tools/build_companion.py                       # -> companion/dist/
python -m http.server -d companion/dist 8000          # http://localhost:8000/ (sicherer Kontext: offline + Installieren gehen)
```

Die Pressseite wird nicht von Hand kopiert: jedes Bauen nimmt die aktuellen `press.h`, `style.h` und
`language.h`. Bei Änderungen an der Pressseite beachten: neue Pico-Routen, die sie abruft, brauchen eine Antwort in
`router.js` (sonst 404), umbenannte ids gerätegebundener Karten müssen in `companion.css` nachgezogen werden, und
neue Texte des Begleiters brauchen einen `GERMAN`-Eintrag (`tools/check_language.py` prüft auch `toolbar.html` und
`tx("…")` in `router.js`). Die CI (`.github/workflows/companion.yml`) baut bei jedem Push und veröffentlicht `main`
über GitHub Pages (einmalig: Repository-Einstellungen → Pages → Source „GitHub Actions“).

Wird ein Los erneut geöffnet (gleiche Erstellzeit und gleicher Name, z. B. nachdem zu Hause weitere Patronen
gesetzt wurden), ersetzt das neue Archiv das alte; im Begleiter geänderte Zusatzdaten werden mit demselben
Dreiwege-Abgleich (`mergeExtra()`) übernommen. Lose lassen sich im Begleiter umbenennen und löschen (nur auf
dem Handy); einzelne Patronen löschen oder Lose anlegen wird abgelehnt.

## Phasen

1. **Rückweg auf dem Pico** – fertig: „Zusatzdaten importieren …“ mit Dreiwege-Abgleich, unbekannte Schlüssel in
   `zusatz.json` bleiben erhalten, `/batches` liefert die Erstellzeit `et`.
2. **Begleiter als Betrachter** – fertig: `.wza`-Leser, fetch-Weiche, Build-Skript, Service Worker + Manifest,
   GitHub Pages aus der CI, Export der Zusatzdaten-Datei (Teilen-Menü, sonst Download), Installationshinweis fürs
   iPhone, Anfrage nach dauerhaftem Speicher.
3. **Schießstand-Ansicht** – fertig: Ansicht „Schießstand“ (nur im Begleiter, Startansicht): aktuelle Patrone mit
   Klasse, Sortierwert und ihrer Kurve über den anderen, v0-Eingabe (Enter = speichern und weiter), Flieger-Knopf,
   Bemerkung, zurück/weiter, Reihenfolge nach Patronen-Nr., Hülsen-Nr. oder Klasse, „nur ohne v0“; Geschwindigkeit
   je Klasse (n, Mittel, SD, ES); Standdaten und Gruppen (Patronen, Streukreis, MOA aus der Entfernung, v0 und
   Klassen der Gruppe); Chronograph-Import. Die Standdaten stehen auch in der Auswertungs-CSV.

Test: Android auf dem eigenen Handy; die iPhone-Punkte (Dateiauswahl, Teilen-Export, Speicher) einmal auf einem
beliebigen iPhone.
