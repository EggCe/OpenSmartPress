# Begleiter für den Schießstand

*English: [README.md](README.md)*

**Stand: Konzept, Phase 1 fertig (Rückweg auf dem Pico). Die Begleiter-App selbst gibt es noch nicht.**

Der Begleiter ist eine Web-App fürs Smartphone (Android und iPhone). Ein Los kommt auf dem Handy mit zum
Schießstand; dort lassen sich Kurven und Statistik offline ansehen, je Patrone Geschwindigkeit, Flieger und
Bemerkung eintragen und die Chronographendaten (z. B. Garmin Xero) einlesen. Zu Hause werden die Notizen wieder in
das Los auf dem Pico übernommen.

## Ablauf

```
Zu Hause (WLAN)                  Am Schießstand (offline)            Wieder zu Hause (WLAN)
Handy öffnet die Pressseite →    Begleiter: „Los öffnen“ → .wza      Begleiter: „Zusatzdaten exportieren“
Los → „Archiv“ (.wza)            Kurven, Klassen A/B/Ausschuss,      → los_NNNN_zusatz.json
landet auf dem Handy             je Patrone v0, Flieger, Bemerkung,  Pressseite: „Zusatzdaten importieren …“
                                 Chronograph-CSV                     → Dreiwege-Abgleich → Los auf dem Pico
```

Die Pressdaten ändern sich am Schießstand nie, nur die Zusatzdaten (`zusatz.json`) – deshalb geht nur diese zurück.
Ein erneuter Import des ganzen `.wza` würde ein zweites Los anlegen (der Archiv-Import legt immer ein neues an).

## Entscheidungen

- **Web-App (PWA) statt nativer App:** eine Codebasis für Android und iOS, kein App-Store, und die Auswertung der
  Pressseite (`src/web/seiten/presse.h`) wird wiederverwendet statt neu geschrieben.
- **Bereitgestellt über GitHub Pages, nicht vom Pico:** Offline-Betrieb und Installation brauchen einen sicheren
  Kontext (HTTPS); `http://waegezelle.local` ist keiner. Die App ist nur statischer Code – die Lose bleiben auf dem
  Handy.
- **Keine direkte Verbindung Begleiter ↔ Pico:** eine HTTPS-Seite darf nicht von `http://` laden (Mixed Content).
  Der Rückweg ist eine Datei, die auf der Pressseite des Pico hochgeladen wird. Robust und ohne zusätzliche
  Firmware-Unterstützung.
- **Wiederverwenden statt neu schreiben:** ein Build-Skript (geplant: `tools/begleiter_bauen.py`) nimmt HTML/JS aus
  `presse.h`, `webstil.h` und `sprache.h` und ergänzt eine fetch-Weiche, die `/sitzungen`, `/sitzung/index`,
  `/sitzung/presse` und `/sitzung/zusatz` aus der IndexedDB beantwortet; gerätegebundene Teile (Pressen,
  Einstellungen, Simulation, Protokoll) werden ausgeblendet. `/cmd`, `/presse/status`, `/presse/roh`, `/zeit`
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
Name: `los_NNNN_zusatz.json`. UTF-8-JSON:

```json
{
  "typ": "waegezelle-zusatz",
  "v": 1,
  "los": { "id": 7, "erstellt": 1765380000, "name": ".308 Win 175 gr", "n": 42 },
  "exportiert": 1765466400,
  "basis":  { "...": "zusatz.json, wie es im Archiv war" },
  "zusatz": { "...": "zusatz.json nach dem Schießstand" }
}
```

- `los`: kennzeichnet das Los. `erstellt` = `SitzungMeta::erstellt` (Unix-Zeit, aus `meta.bin` im Archiv;
  `/sitzungen` liefert sie als `et`). Die Pressseite sucht das Los mit dieser Erstellzeit (die Nummer kann sich
  durch einen Archiv-Import geändert haben; bei mehreren Treffern entscheidet der Name); bei `erstellt = 0` (Pico
  hatte keine Uhrzeit) müssen Nummer und Name passen. `n` (Pressungen) ist nur zur Information.
- `basis` / `zusatz`: Format von `zusatz.json` (Ladedaten `lad`, Sortierung `sort`, nächste Hülse `nh`,
  v0-Einheit `ve`, je Pressungsnummer `p` = `{h, v, c, f, b}`, siehe README). Weitere Schlüssel (z. B. `stand` für
  Schießstanddaten: Datum, Ort, Temperatur, Entfernung, Gruppen) sind erlaubt; die Pressseite erhält unbekannte
  Schlüssel.
- **Abgleich** (`zZusammenfuehren()` in `presse.h`), je Blattfeld (in Objekte wird hineingegangen, Arrays und Werte
  sind Blätter): nur in der Datei geändert → übernommen; nur auf dem Pico oder gar nicht geändert → Pico-Wert
  bleibt; auf beiden Seiten verschieden geändert → Konflikt, der Dialog listet sie auf und fragt, ob Datei oder Pico
  gewinnt. Ein in der Datei entferntes Feld wird auf dem Pico entfernt (wenn dort noch der alte Wert stand).
- Das Ergebnis muss in `SITZUNG_ZUSATZ_MAX` (16 KB) passen; Fotos bleiben deshalb auf dem Handy.

## Phasen

1. **Rückweg auf dem Pico** – fertig: „Zusatzdaten importieren …“ mit Dreiwege-Abgleich, unbekannte Schlüssel in
   `zusatz.json` bleiben erhalten, `/sitzungen` liefert die Erstellzeit `et`.
2. **Begleiter als Betrachter**: `.wza` in JS lesen (Aufbau im README, `src/archiv.h`), Build-Skript mit
   fetch-Weiche, Service Worker + Manifest, Veröffentlichung über GitHub Pages aus der CI; Plattformpunkte aus der
   Tabelle oben.
3. **Schießstand-Ansicht**: kompakte Handy-Ansicht (aktuelle Patrone, Klasse, kleine Kurve, v0-Eingabe,
   Flieger-Schalter, Bemerkung, weiter/zurück), Schießstanddaten (`stand`), Chronograph-CSV-Import (vorhandenes
   `chronoLesen()`), Export der Zusatzdaten-Datei.

Test: Android auf dem eigenen Handy; die iPhone-Punkte (Dateiauswahl, Teilen-Export, Speicher) einmal auf einem
beliebigen iPhone.
