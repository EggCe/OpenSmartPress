# TODO: Inbetriebnahme auf dem Raspberry Pi Pico 2 W

Offen, bis die Hardware (Pico 2 W) da ist. Firmware übersetzt ohne Warnungen, `tools/ram_pruefen.py`, Host-Tests und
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
- [ ] Pressung mit `sim an`, Sitzung speichern (Flash-Schreiben bei angehaltenem Kern 1),
      auf der Pressseite wird die Rohdaten-CSV angeboten (Puffer jetzt 16384 Werte)
- [ ] WLAN verbinden und Einrichtungs-Hotspot (START + STOPP beim Einschalten)
- [ ] `wd test 0` und `wd test 1`: Neustart, danach nennt `wd` den richtigen Grund
      (Reset-Grund des Cores ist für den RP2350 als „untested“ markiert)
- [ ] `enc` (nur mit Teiler, siehe oben)

## Einrichtungs-Assistent (/einrichtung) und Entwicklermodus

- [ ] Frischer Pico (`w ja`, `wlan vergessen ja`, `einr neu`, `s`): Hotspot → /wlan → „Nächster Schritt“ zeigt die
      Adresse; aus dem eigenen Netz öffnet / den Assistenten von selbst
- [ ] Schritt Waage: 2000 SPS werden gesetzt, Tara, `k`, Nullkontrolle, Speichern; Empfindlichkeit plausibel
- [ ] Schritt Antrieb: Schritte/mm aus 4000 Pulsen / 5 mm = 800, Hub, Maximalkraft, ENA, ALM übernommen und gespeichert
- [ ] Antrieb prüfen: 2 mm aufwärts fährt wirklich aufwärts; „Nach unten“ stellt `mp dir` um; 10-mm-Weg stimmt mit
      dem Messschieber; Korrektur von Schritte/mm funktioniert
- [ ] Ohne `einr antrieb ok`: `mot kal` und START werden verweigert (Meldung), mit `sim an` nicht
- [ ] Hub kalibrieren im Assistenten, Fehlerhinweis bei „kein Kontakt“ (Presskopf zu hoch)
- [ ] „Später“: Hauptseite leitet im selben Tab nicht mehr um; neuer Tab wieder schon
- [ ] Entwicklermodus aus: kein Protokoll, keine Simulation, /geraet leitet um; an: alles wie vorher

## Seiten während der Pressung, feinere Kurven (gzip-Seiten, PROBEN_N 8192, 1984 Punkte)

- [ ] Alle Seiten laden (Messseite, Pressseite, /wlan, auch über den Hotspot); im Browser `Content-Encoding: gzip`
- [ ] Pressseite **während einer Pressung** neu laden, bei 2000 SPS und bei 30 000 SPS: keine verlorenen Proben
      (`probenVerloren` / „Verlorene Werte“ in `i`), Pico-Kurve vollständig, laufende Kurve erscheint nach dem Laden
- [ ] Langsamer Client (Handy am Rand des WLAN) lädt die Pressseite während einer Pressung: nichts geht verloren
- [ ] Pressung mit vollen 1984 Punkten (z. B. 45 mm Pressweg) speichern: Speichern dauert < 1 s (Kern 1 angehalten,
      Watchdog 1 s), Kurve, CSV- und JSON-Export vollständig
- [ ] Freier Heap (`i`) nach längerem Betrieb mit WLAN noch deutlich über 0 (statischer RAM jetzt ca. 402 KB)

Vorher am alten Pico W: Sitzungen als CSV/JSON exportieren, Einstellungen (`i`, `mp`) notieren — sie wandern nicht mit.

## Firmware als UF2 über GitHub-Releases

Übergang bis zum Update über die Weboberfläche: Tag `v*` → CI baut, Release mit `.uf2` (README „Firmware aufspielen
(UF2)“).

- [ ] Erstes Release taggen (z. B. `v0.9.0-rc1`) und prüfen, dass der Job `release` die Dateien anhängt
- [ ] An der Hardware prüfen: UF2 aus dem Release per BOOTSEL aufspielen; Lose, Einstellungen und `/wlan.bin`
      bleiben erhalten; Version in Einstellungen › Firmware, `i` und `#CFG`
- [ ] Motorausgänge (PUL/DIR/ENA) im BOOTSEL-Modus und beim Neustart: kein Schritt, ENA aus? Danach den Hinweis
      „24 V des Treibers aus“ in README/help ggf. abschwächen

## Steuerplatine v1.1 (künftig)

Andere Steckverbinder, andere LED-Farbe, mehr Status-LEDs, 24 V für den HB808C über das Board (eigene 2-polige Buchse, nicht J1, max. 5 A) – Details in `pcb/README.md` („Nächste Version (v1.1)“).
Die Fertigungsdaten von v1.0 (`pcb/steuerplatine/fertigung/v1.0/`) nicht überschreiben, v1.1 neu exportieren.
