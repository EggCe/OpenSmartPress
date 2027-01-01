# TODO: Inbetriebnahme auf dem Raspberry Pi Pico 2 W

Offen, bis die Hardware (Pico 2 W) da ist. Firmware übersetzt ohne Warnungen, `tools/check_ram.py`, Host-Tests und
Sprachprüfung laufen durch; auf echter Hardware ist noch nichts geprüft.

## Encoder-Eingänge GP10/GP11 (Erratum RP2350-E9)

- [ ] Klären, ob am Aufbau etwas an GP10/GP11 hängt. Im aktuellen Aufbau gibt es **keine Widerstände**, also auch
      keinen Spannungsteiler 10 kΩ / 20 kΩ, wie ihn README und `docs/hardware.md` für den Prüfbefehl `enc` annehmen.
  - Nichts angeschlossen (Encoder nur am HB808C): kein Handlungsbedarf, `enc` zeigt dann zufällige Pegel.
  - Encoder-Signale EA+/EB+ (5 V) direkt am Pico: abklemmen, nur über den Teiler anschließen.
- [ ] Wenn `enc` gebraucht wird: Teiler 10 kΩ / 20 kΩ je Spur aufbauen. Die Firmware schaltet keine internen
      Pull-downs mehr ein (E9: der Pin kann bei ca. 2 V hängen bleiben); den LOW-Pegel liefert der 20-kΩ-Widerstand.
- [ ] Mit `i` das Stepping ablesen („Prozessor: RP2350 A2“ = von E9 betroffen) und in `docs/hardware.md` eintragen.

## Prüfungen an der Hardware

- [ ] `i`: Stepping, 150 MHz, SPI ca. 1,875 MHz
- [ ] `wd`: Stapel-Hochwassermarken beider Kerne werden angezeigt
- [ ] `nv` bis 30 000 SPS: „Verlorene Werte“ bleibt 0
- [ ] Motor stoppt bei Kontakt bzw. Maximalkraft (Kraftüberwachung im ADC-Interrupt)
- [ ] Nachgiebigkeitsausgleich: Setzen auf den Anschlag der Matrize endet mit „Anschlag der Matrize“ statt bei der
      Maximalkraft (zuerst mit kleinem `mp fmax`); normale Patronen enden weiter am Ziel
- [ ] `mp diestop 1`: Patronen enden mit „die stop“, lassen sich danach nicht mehr nachdrücken; ohne erkannten
      Anschlag „Nicht aufgesessen“
- [ ] `mp stopforce 9000`: Endkraft etwa 110 N über dem Knick, kein Restweg, Status „abgeschlossen“
- [ ] Direkt nach einer neuen Tara mit anderer Last `mot cal`: Kontakt erst am Werkzeug, nicht in der Luft
- [ ] Pressung mit `sim on`, Sitzung speichern (Flash-Schreiben bei angehaltenem Kern 1),
      auf der Pressseite wird die Rohdaten-CSV angeboten (Puffer jetzt 16384 Werte)
- [ ] WLAN verbinden und Einrichtungs-Hotspot (START + STOPP beim Einschalten)
- [ ] `wd test 0` und `wd test 1`: Neustart, danach nennt `wd` den richtigen Grund
      (Reset-Grund des Cores ist für den RP2350 als „untested“ markiert)
- [ ] `enc` (nur mit Teiler, siehe oben)

## Einrichtungs-Assistent (/setup) und Entwicklermodus

- [ ] Frischer Pico (`w yes`, `wifi forget yes`, `setup reset`, `s`): Hotspot → /wifi → „Nächster Schritt“ zeigt die
      Adresse; aus dem eigenen Netz öffnet / den Assistenten von selbst
- [ ] Schritt Waage: 2000 SPS werden gesetzt, Tara, `k`, Nullkontrolle, Speichern; Empfindlichkeit plausibel
- [ ] Schritt Antrieb: Schritte/mm aus 4000 Pulsen / 5 mm = 800, Hub, Maximalkraft, ENA, ALM übernommen und gespeichert
- [ ] Antrieb prüfen: 2 mm aufwärts fährt wirklich aufwärts; „Nach unten“ stellt `mp dir` um; 10-mm-Weg stimmt mit
      dem Messschieber; Korrektur von Schritte/mm funktioniert
- [ ] Ohne `setup drive ok`: `mot cal` und START werden verweigert (Meldung), mit `sim on` nicht
- [ ] Hub kalibrieren im Assistenten, Fehlerhinweis bei „kein Kontakt“ (Presskopf zu hoch)
- [ ] „Später“: Hauptseite leitet im selben Tab nicht mehr um; neuer Tab wieder schon
- [ ] Entwicklermodus aus: kein Protokoll, keine Simulation, /device leitet um; an: alles wie vorher

## Seiten während der Pressung, feinere Kurven (gzip-Seiten, SAMPLES_N 8192, 1984 Punkte)

- [ ] Alle Seiten laden (Messseite, Pressseite, /wifi, auch über den Hotspot); im Browser `Content-Encoding: gzip`
- [ ] Pressseite **während einer Pressung** neu laden, bei 2000 SPS und bei 30 000 SPS: keine verlorenen Proben
      (`samplesLost` / „Verlorene Werte“ in `i`), Pico-Kurve vollständig, laufende Kurve erscheint nach dem Laden
- [ ] Langsamer Client (Handy am Rand des WLAN) lädt die Pressseite während einer Pressung: nichts geht verloren
- [ ] Pressung mit vollen 1984 Punkten (z. B. 45 mm Pressweg) speichern: Speichern dauert < 1 s (Kern 1 angehalten,
      Watchdog 1 s), Kurve, CSV- und JSON-Export vollständig
- [ ] Freier Heap (`i`) nach längerem Betrieb mit WLAN noch deutlich über 0 (statischer RAM jetzt ca. 406 KB)

## Firmware als UF2 über GitHub-Releases

Übergang bis zum Update über die Weboberfläche: Tag `v*` → CI baut, Release mit `.uf2` (README „Firmware aufspielen
(UF2)“). Erstes Release `v0.9.0-rc1` ist veröffentlicht.

- [ ] An der Hardware prüfen: UF2 aus dem Release per BOOTSEL aufspielen; Lose, Einstellungen und `/wlan.bin`
      bleiben erhalten; Version in Einstellungen › Firmware, `i` und `#CFG`
- [ ] Motorausgänge (PUL/DIR/ENA) im BOOTSEL-Modus und beim Neustart: kein Schritt, ENA aus? Danach den Hinweis
      „24 V des Treibers aus“ in README/help ggf. abschwächen

## Steuerplatine v1.1

Entwurf fertig (2026-12-05), **ungetestet – nicht bestellen**: feste KF301-Schraubklemmen, Power-LED blau, LED 5VA, fünf lila Status-LEDs; die 24 V des
HB808C laufen nicht über die Platine. Details in `pcb/README.md` („Nächste Version (v1.1)“).
- [ ] `jlcpcb_export.py v1.1`, JLCPCB-Vorschau prüfen (Drehwinkel KF301/LEDs), bestellen, Tag `steuerplatine-v1.1`.
  Die Fertigungsdaten von v1.0 (`pcb/steuerplatine/fertigung/v1.0/`) nicht überschreiben.
- [ ] Wenn die Platinen da sind: Firmware für die Status-LEDs (aktiv low; PRESSE GP14, SENSOR GP13, ALARM GP12,
  MOTOR GP9, WLAN GP8): Pins in `src/config.h`, Ansteuerung auf Kern 0 (WLAN verbunden/Hotspot blinkt, Antrieb
  beschäftigt, ALM/Stoppfehler, Sensorfehler, Pressung läuft), Befehl `led test` (+ `zeigeHilfe()`, help.md/help.de.md).

## Firmware-Update über GitHub und die Weboberfläche (geplant, noch nicht begonnen)

Plan vom 2026-12-06. Der Core bringt alles mit: OTA-Bootloader (12 KB, auch RP2350 ARM; Abbild als Datei im
LittleFS, beim Neustart kopiert, stromausfallsicher), gzip-Abbilder, Signaturprüfung (`public.key`/`private.key`).
Der Browser lädt von GitHub und reicht die Datei an den Pico weiter (kein TLS auf dem Pico; `raw.githubusercontent.com`
sendet `Access-Control-Allow-Origin: *`). Erstes Release: `v0.9.0-rc1` (UF2 über CI).

- [ ] Entscheiden: Schlüsselpaar erzeugen, Private Key als GitHub-Secret (Verlust = nur noch USB-Flash möglich);
      Update für alle Bediener (mit Rückfrage) oder nur im Entwicklermodus; eigener Branch von `main`
- [ ] CI-Job bei Tag `v*`: bauen, gzip, signieren, GitHub-Release mit `opensmartpress-<version>.bin.gz.signed`,
      `firmware/latest.json` (Version, Größe, SHA-256, Änderungstext, Mindestversion). Vorher im Updater-Code
      prüfen, ob die Signatur über die gepackte Datei geprüft wird (erst packen, dann signieren)
- [ ] Firmware: `GET /update/info` (Version, freier LittleFS-Platz, Update möglich?) und `POST /update` (Rohdaten wie
      `/batch/import`, `webWriteAllowed()`; verweigert bei fahrendem Antrieb, Pressung, Auftrag, < ca. 350 KB frei;
      stückweise mit `webBackground()`/`watchdogHold()`; falsche Signatur → Datei löschen; ENA aus, Neustart);
      START gesperrt während des Updates (`pressReady()`-Grund)
- [ ] Weboberfläche (Einstellungen, Karte „Firmware“): installierte Version, „Nach Update suchen“, Änderungstext,
      „Installieren“ mit Fortschritt und Warten auf den Neustart, „Datei auswählen …“ (Hotspot/offline), Rückfrage bei
      älterer Version; `GERMAN`, help/README (DE/EN), CLAUDE.md (Release- und Schlüsselablauf)
- [ ] Erste Firmware mit Update-Funktion einmal per USB aufspielen
- [ ] An der Hardware prüfen: Update per WLAN und per Datei, Stromausfall beim Kopieren, falsche Signatur, zu wenig
      Platz, Lose und Einstellungen bleiben erhalten, Motorausgänge während des Neustarts (kein Schritt am HB808C)
