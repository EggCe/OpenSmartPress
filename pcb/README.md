# Steuerplatine (v1.0)

Trägerplatine für den Pico 2 W(H), ADS1256 (direkt bestückt), LT3042 und die Motorsignale, versorgt aus dem
24-V-Netzteil des Motortreibers. KiCad 10, 2 Lagen, 126 × 55 mm (vier M3-Löcher in den Ecken, Lochbild 119 × 48 mm), für JLCPCB-Bestückung (SMD) ausgelegt;
Schraubklemmen und Buchsenleisten für den Pico sind THT.

![Bestückte Steuerplatine von JLCPCB, Steckleisten J2–J4 und Pico-Buchsenleisten noch ohne Pico](pcbV0-1.jpeg)

**Stand v1.0 (2026-12-04):** funktionsfähig, Fertigungsdaten in `steuerplatine/fertigung/v1.0/` freigegeben und mit
dem Git-Tag `steuerplatine-v1.0` eingefroren (Gerber vom 2026-11-25, CPL mit U1-Korrektur vom 2026-11-27; ein neuer
Export ergibt bis auf die Zeitstempel dieselben Dateien). Geroutet (Freerouting 2.5 + Nachbearbeitung), ERC 0,
DRC 0, keine offenen Verbindungen, Schaltplan = Platine (`--schematic-parity`), alle Teile mit LCSC-Nummer.
Für eine Nachbestellung `fertigung/v1.0/` hochladen. Geplante Änderungen für v1.1: [unten](#nächste-version-v11).

## Erzeugen

`steuerplatine/` entsteht in zwei Schritten aus `werkzeug/entwurf.py` (Bauteile, Netze, Platzierung):

```
"C:/Program Files/KiCad/10.0/bin/python.exe" pcb/werkzeug/platine_erzeugen.py
"C:/Program Files/KiCad/10.0/bin/python.exe" pcb/werkzeug/routen.py --behalten --jar freerouting-2.5.0.jar --java <jdk-25>/bin/java.exe --durchgaenge 30
```

1. `platine_erzeugen.py`: Schaltplan, eigene Symbolbibliothek, Projekt (Netzklassen) und die platzierte, ungeroutete
   Platine. **Überschreibt `steuerplatine.kicad_pcb` samt Leiterbahnen.**
2. `routen.py`: Specctra-Export, Freerouting (braucht Java 25), Import, danach `nachbearbeiten.py`
   (GND-Vias an Pads, im 5-mm-Raster und in Flächeninseln; LT3042 OUT–OUTS und GND-Pin ans Thermal-Pad; Mindestbreite).
   `--behalten` ist nötig: ohne löscht `routen.py` alle vorhandenen Bahnen, auch die von `platine_erzeugen.py`
   vorgegebene Reglerschleife (`VORROUTEN`).

Nur Werte oder LCSC-Nummern in `entwurf.py` geändert (gleiche Footprints): `platine_erzeugen.py --nur-felder`
erneuert den Schaltplan und gleicht die geroutete Platine ab, ohne Leiterbahnen anzufassen.

Wird die Platine in KiCad von Hand weiterbearbeitet, ist ab dann die `.kicad_pcb` die Quelle: Schaltplanänderungen
per „Platine aus Schaltplan aktualisieren“ (F8) übernehmen und die Skripte nicht mehr laufen lassen.

## JLCPCB

```
"C:/Program Files/KiCad/10.0/bin/python.exe" pcb/werkzeug/jlcpcb_export.py v1.1
```

**Freigegebene Fertigungsdaten werden nie überschrieben.** Jede Version bekommt einen eigenen Ordner
`steuerplatine/fertigung/<version>/`; existiert er schon, bricht das Skript ab. Neue Version = neue Nummer (und
Git-Tag `steuerplatine-<version>` bei der Freigabe). Probe-Exporte unter einer Arbeitsversion (z. B. `v1.1-entwurf`)
wieder löschen, nicht committen. Das Skript schreibt nach `steuerplatine/fertigung/<version>/`: `steuerplatine_gerber.zip` (Gerber + Excellon), `steuerplatine_bom.csv`,
`steuerplatine_cpl.csv` und `von_hand.csv`. Bestellung: 2 Lagen, 1,6 mm, ZIP hochladen, „PCB Assembly“ (Oberseite),
BOM und CPL hochladen. Drehwinkel in der Bestückungsvorschau prüfen, besonders SOT-23(-6), SOT-223, SOIC, SSOP, MSOP,
Dioden und der Elko (Korrekturen in `DREH_KORREKTUR`).

JLCPCB bestückt alles (Option „Standard“-PCBA, THT inklusive): die gewinkelten Stiftleisten der steckbaren
Schraubklemmen J2–J4 (KANGNEX WJ15EDGRC-3.81, Footprint Phoenix MC 1,5/x-G-3,81), die 24-V-Hohlbuchse J1
(DC-005-A200, C720557, 5,5 × 2,1 mm, Mitte = Plus, 30 V / 3 A; die meisten DC-005 sind nur für 12 V), Stiftleiste J5, die beiden
Buchsenleisten J6/J7 (2541FV-20P-B) für den Pico und den Quarz Y1. Nur der Pico wird selbst eingesteckt.

Die **Schraubstecker** gehören nicht zur Bestückung, sie werden lose bei LCSC (oder im JLCPCB-Warenkorb als Teile)
mitbestellt, je Platine einmal. `jlcpcb_export.py` schreibt sie als `fertigung/lose_teile.csv` (aus
`entwurf.LOSE_TEILE`; Spalten LCSC-Nummer, Menge je Platine, Bezeichnung – für den LCSC-BOM-Upload Menge mit der
Platinenzahl multiplizieren). Sie stehen absichtlich nicht in der Bestückungs-BOM, sonst sucht JLCPCB eine CPL-Position:

| Buchse | Platine (bestückt) | Schraubstecker (lose) |
|---|---|---|
| J2 HB808C | C14235 WJ15EDGRC-3.81-8P | C14234 WJ15EDGK-3.81-08P |
| J3 Wägezelle | C8395 WJ15EDGRC-3.81-05P | C3804 WJ15EDGK-3.81-05P |
| J4 Taster | C8406 WJ15EDGRC-3.81-03P | C8413 WJ15EDGK-3.81-03P |

**Quarz 8 MHz statt 7,68 MHz** (Y1 49SAT08000122080, C479151, HC-49S SMD, 12 pF Last; C24/C25 15 pF C0G):
7,68 MHz führt LCSC nicht. Laut Datenblatt (SBAS288K) erlaubt der ADS1256 mit Quarz 2–10 MHz („Any crystal should
work“, TI nennt selbst ECS-80-5-4 mit 8 MHz). Folgen: alle Datenraten sind um den Faktor 8/7,68 = 1,0417 höher als
die Tabelle (2000 → 2083 SPS), die 50/60-Hz-Kerben der langsamen Raten (≤ 60 SPS) verschieben sich entsprechend;
SCLK-Grenze f/4 = 2 MHz (Firmware 1,9 MHz) und die Wartezeiten t6/t10/t11 passen weiter.
**Firmware umgestellt (2026-12-03):** `ADS_TAKT_HZ = 8000000` in `src/konfig.h` (für das alte ADS1256-Modul
7680000). Die Raten behalten ihre Namen (Stufen der 7,68-MHz-Tabelle, `r 2000`); Anzeige, `i`, `#CFG` und Web-UI
zeigen die tatsächliche Rate, Zeitbezüge (Filter, Timeouts, Pressaufzeichnung) rechnen mit ihr.

`von_hand.csv` bleibt leer, solange jedes Teil eine LCSC-Nummer hat.

Drehwinkel in der JLCPCB-Vorschau geprüft (2026-11-24): ICs, SOT-23/-6, SOT-223 mit Korrektur richtig – außer U1
(LMR16006, C87080): der JLCPCB-Techniker hat sie 2026-11-25 auf 0° gesetzt (Einzelkorrektur `DREH_TEIL`); Dioden und
Elko ohne Korrektur; Stift-/Buchsenleisten +270°. Die Hohlbuchse J1 und die steckbaren Klemmen J2–J4 haben keine
Korrektur: in der Vorschau muss die Steckeröffnung zum Platinenrand zeigen.

Lagerbestand geprüft am 2026-11-24 mit den LCSC-Produktdaten; ausverkaufte Basic-Teile (10k, 100 nF, 1 µF, 10 nF)
wurden durch gleichwertige Extended-Teile ersetzt, die Spule durch die 5×5-Bauform CYN5040, der Elko durch
100 µF/50 V 8×10,5. Ist beim Bestellen wieder etwas ausverkauft: Ersatz in `entwurf.py` (`LCSC`) eintragen, bei
gleichem Footprint `platine_erzeugen.py --nur-felder`, sonst neu erzeugen und routen; danach `jlcpcb_export.py`
mit einer neuen Versionsnummer.

Teuerste Teile (LCSC, Stand 2026-11): ADS1256IDBR ca. 6,30 $, LT3042EMSE ca. 4,90 $, REF5025AIDR ca. 1,00 $,
LMR16006X ca. 0,60 $; die meisten Passiven sind Basic-Teile, die ICs und Sonderwerte Extended (Rüstgebühr je Sorte).

## Aufbau

| Block | Inhalt |
|---|---|
| Eingang | J1 24 V Hohlbuchse 5,5 × 2,1 mm, F1 PTC 0,5 A, D1 SS210 (Verpolschutz), D2 SMBJ33CA, C1 100 µF/50 V (8×10,5) |
| 6,5 V | U1 LMR16006X (60 V, 0,6 A, 700 kHz), L1 22 µH 1,4 A (CYN5040, 5×5), D3 SS210, R3/R4 75k/10k → 0,765 V × 8,5 = 6,50 V; Schleife C3 → VIN → SW → D3 → C3 kompakt und von Hand vorgegeben (`VORROUTEN`) |
| 5 V digital | U2 AMS1117-5.0 (oder LDL1117S50R, gleiche Belegung) → Pico VSYS über D4 (B5819W), Motor-Optokoppler, Power-LED |
| 5,00 V analog | FB1 + U6 LT3042 (R6 49,9k 0,1 %, C10 4,7 µF) → Brücke (J3), ADS1256 AVDD, REF5025 |
| ADC | U4 ADS1256, U5 REF5025 (2,5 V, ersetzt ADR03), Y1 8 MHz, Eingangsfilter 100 Ω / 10 nF diff. / 1 nF, SPI-Serienwiderstände 33 Ω, DVDD = 3V3 des Pico |
| Motor | Q1–Q3 AO3400A schalten PUL−/DIR−/ENA− gegen GND (gemeinsame Anode 5 V; High am Pin = Opto an, also `mp inv 0` – anders als der Pegelwandler des Testaufbaus), ALM über 1k + 10k Pull-up an GP5; J2 8-polig |
| Taster | J4 START/STOPP/GND, je 1k Serie, 10k Pull-up, 100 nF |
| Erweiterung | J5: 3V3, GP10, GP11, GP26, GP27, GND (z. B. Encoder-Teiler für `enc`) |
| Pico | steckt auf J6 (Pins 1–20) und J7 (Pins 21–40); Antennen-Sperrfläche und Umriss aus dem Pico-Footprint |

Pinbelegung wie `src/konfig.h` (GP2–7, GP16–21). Der Pico steckt auf Buchsenleisten, USB an der Unterkante, Antenne
oben rechts über der Sperrfläche des Footprints. Eine durchgehende GND-Fläche (TI-Empfehlung für den ADS1256),
Schaltregler unten links weit weg vom ADC.

Not-Halt bleibt extern (README): das Schütz trennt nur die 24 V des HB808C; die Platine hängt vor dem Schütz. ENA
zusätzlich über einen Öffner-(Spiegel-)Kontakt des Schützes zwischen ENA− und GND (J2 Pin 8) sperren – nicht über
einen Öffner in der ENA+-Leitung: mit `mp ena 1` (Opto an = Motor aus) würde Öffnen den Motor freigeben.

## Prüfung vor der Bestellung (2026-11-24)

**Datenblätter** (Text aus den PDFs gelesen): ADS1256 (TI SBAS288K), LMR16006 (TI SNVSA24), LT3042 (ADI, Pinbild und
Blockschaltbild), REF5025 (TI SBOS410), Pico (RP-008307) – Pinbelegungen der Symbole und Beschaltung stimmen.

**Automatische Prüfung** (kicad-happy: Schaltplan, Platine, Querprüfung, EMV, Wärme, Gerber). Behoben: Vias in
GND-Pads (Lot fließt ab), C1 zu nah am Rand, keine Passmarken, keine Messpunkte, Restring-Regel. Bewusst so belassen:
Steckerflächen über dem Rand (Steckeröffnung am Rand), „5 V/3,3 V ohne Pegelwandler“ an CS/DRDY/PDWN (ADS1256-Digital
läuft mit DVDD = 3,3 V), AGND_PICO (über R32 an GND), EMV-Punktzahl (Hinweise für Vorprüfung, keine Fehler). Kein
SPICE (kein Simulator installiert).

**Inbetriebnahme** (Messpunkte TP1–TP7: 24V, 6V5, 5V, 5VA, 3V3, VREF, GND):
1. Ohne Pico, Labornetzteil 24 V mit Strombegrenzung ca. 100 mA: 6V5 ≈ 6,5 V, 5V ≈ 5 V, 5VA = 5,00 V, VREF = 2,500 V.
2. Pico einstecken (3V3 ≈ 3,3 V), `i` (Datenrate „2083,3 SPS (Stufe 2000, Quarz 8,000 MHz)“, `nv` zeigt die gemessene Rate) und Rauschmessung.

## Vor der Bestellung prüfen (nicht gegen Datenblätter verifiziert)

- [x] ADS1256-Pinbelegung des eigenen Symbols gegen das TI-Datenblatt (SBAS288K, Pins 1–28) – stimmt
- [x] ADS1256: unbenutzte Analogeingänge offen (laut Datenblatt), D1–D3 nach Reset Eingänge (100k an GND passt),
      Quarz-Kondensatoren 5–20 pF (15 pF), eine gemeinsame GND-Fläche
- [x] Firmware auf 8 MHz umstellen (2026-12-03; auf der Platine noch prüfen: gemessene Rate ≈ 2083 SPS)
- [x] LT3042: Pinbild MSE-10, SET 100 µA (49,9k → 4,99 V), PGFB-Schwelle 300 mV, ILIM an GND, EN/UV an IN
- [x] LMR16006: Pins, FB 0,765 V, asynchron (Freilaufdiode nötig), SHDN bis 65 V / 1,25 V Schwelle, CB 0,1 µF, 22 µH
- [x] REF5025: Pins, Cout 1–100 µF, VIN ≥ VOUT + 0,2 V, C an TRIM/NR
- [x] Pico: VSYS 1,8–5,5 V über Schottky („power ORing“), 3V3 < 300 mA
- [ ] Footprints gegen die gewählten Teile: L1 CYN5040-22UH auf FNR5040S-Pads, WJ15EDGRC-3.81 auf Phoenix MC
      1,5/x-G-3,81 (gleiches Raster, Bohrung 1,2 mm), Y1 HC-49 SMD
- [ ] Lagerbestand beim Hochladen; Stand 2026-11-24 (LCSC) alle Teile ≥ 1 200 Stück, knappste: SMBJ33CA,
      CL32B475KBJNNNE (C2), LT3042
- [ ] Layout: Taster- und Erweiterungsleitungen laufen auf F.Cu quer durch die Mitte; die GND-Fläche auf B.Cu ist
      unter ADC und Schaltregler durchgehend
- [ ] 24 V liegt am unteren Ende des HB808C (24–80 V, empfohlen 36/48 V): weniger Drehmoment bei hoher Drehzahl

## Nächste Version (v1.1)

Geplant, noch nicht umgesetzt (v1.0 bleibt unverändert in `fertigung/v1.0/`):

- [ ] **Andere Steckverbinder** für J1–J4 (statt Hohlbuchse DC-005 und KANGNEX WJ15EDGRC-3.81): Typ auswählen,
      LCSC-Bestand prüfen, Footprints, `LCSC` und `LOSE_TEILE` in `entwurf.py` anpassen, Drehwinkel in der
      JLCPCB-Vorschau neu prüfen (`DREH_KORREKTUR`).
- [ ] **Andere Farbe der Power-LED** D5 (jetzt weiß, C2290, Vorwiderstand R5 1k an 5 V; R5 an Farbe und
      Helligkeit anpassen).
- [ ] **Mehr Status-LEDs** für sichtbare Rückmeldung der Platine, z. B. 6V5/5V/5VA/3V3 vorhanden, WLAN, Motor
      aktiv/Alarm (ALM), Sensorfehler, Pressung läuft. Freie Pico-GPIOs: GP0, GP1, GP8, GP9, GP12–GP15, GP22, GP28
      (GP10/11/26/27 liegen auf J5). Für GPIO-LEDs Pins in `src/konfig.h` und Ansteuerung in der Firmware ergänzen;
      ggf. Silkscreen-Version auf v1.1 setzen.
- [ ] **24 V für den Motortreiber über das Board:** eigener 2-poliger Eingang für die 24 V des Netzteils (nicht über
      J1) und ein Ausgangsstecker zum HB808C, die Spannung wird auf der Platine nur durchgereicht. Dabei beachten:
      - Strom: max. 5 A (im Betrieb, abweichend vom Datenblatt-Spitzenstrom 13 A). Eingangs- und Ausgangsbuchse
        sowie Leiterbahnen für ≥ 5 A dauerhaft auslegen (breite Flächen, beide Lagen; Erwärmung prüfen).
      - Getrennt vom Platinenpfad: kein Strom über J1, F1 (PTC 0,5 A) oder D1 (SS210); ggf. eigene Sicherung im
        Motorpfad.
      - Not-Halt: das Schütz muss weiter nur den HB808C trennen, die Platine bleibt versorgt. Den Motorpfad also über
        das externe Schütz führen (z. B. Klemmen „zum Schütz“ / „vom Schütz zum Treiber“) – im README (Not-Halt) und
        in `docs/hardware.md` nachziehen.
      - Masse: der Motorrückstrom darf nicht durch die ADC-Massefläche fließen; Motor-GND getrennt führen und nur an
        einem Punkt mit der Platinenmasse verbinden (oder ganz getrennt lassen, falls beide Eingänge vom selben
        Netzteil kommen – Masseschleife vermeiden).
