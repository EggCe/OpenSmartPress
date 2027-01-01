# OpenSmartPress

![OpenSmartPress: Presse mit Schrittmotor und Wägezelle neben einem Laptop mit der Weboberfläche und Setzkurven](docs/osp.jpeg)

**Im Browser ausprobieren:** [Begleiter-App](https://eggce.github.io/OpenSmartPress/) – die Pressseite ohne Pico, öffnet mit einem Beispiel-Los ([Details](companion/README.de.md))

[English](README.md) · **Deutsch**

Präzise Kraft- und Gewichtsmessung mit einer 50-kg-Wägezelle, einem 24-Bit-ADC **ADS1256** und einem
**Raspberry Pi Pico 2 W**. Die Messwerte erscheinen live im Browser über WLAN; USB dient nur zur Einrichtung und Diagnose (serieller Monitor).
Datenraten von 2,5 bis 30 000 Messungen pro Sekunde lassen sich im Betrieb umschalten.

> Die Firmware läuft nur auf dem **Raspberry Pi Pico 2 W (RP2350)**.

> Stand: Firmware und Weboberfläche sind auf der Steuerplatine (`pcb/`, v1.0) im Einsatz. Einstellungen und
> Grenzwerte sind auf den unten beschriebenen Aufbau zugeschnitten.

**Video:** OpenSmartPress im Einsatz (Klick auf das Bild öffnet YouTube)

[![OpenSmartPress auf YouTube](https://img.youtube.com/vi/wHO0QPex5B8/hqdefault.jpg)](https://www.youtube.com/watch?v=wHO0QPex5B8)

## Inhalt

- [Funktionen](#funktionen)
- [Hardware](#hardware)
  - [Anschlüsse](#anschlüsse)
  - [Antrieb](#antrieb)
- [Software einrichten](#software-einrichten)
  - [Firmware aufspielen (UF2)](#firmware-aufspielen-uf2)
- [Bedienung](#bedienung)
  - [Weboberfläche](#weboberfläche)
  - [Erste Inbetriebnahme (Einrichtungs-Assistent)](#erste-inbetriebnahme-einrichtungs-assistent)
  - [WLAN einrichten](#wlan-einrichten)
  - [Erste Schritte über USB (ohne Assistent)](#erste-schritte-über-usb-ohne-assistent)
  - [Befehle](#befehle)
  - [Antrieb einrichten und Endpunkt kalibrieren](#antrieb-einrichten-und-endpunkt-kalibrieren)
  - [Pressen (Produktion)](#pressen-produktion)
  - [Steifigkeitsprüfung bis 20 kg](#steifigkeitsprüfung-bis-20-kg)
  - [KI-Agenten (MCP)](#ki-agenten-mcp)
- [Beispielmessung: Rauschen nach Datenrate](#beispielmessung-rauschen-nach-datenrate)
- [Aufbau der Software](#aufbau-der-software)
  - [Datenformate](#datenformate)
- [Hinweise](#hinweise)
- [Lizenz](#lizenz)

## Funktionen

- **Dauerbetrieb des ADS1256** (RDATAC) mit DRDY-Interrupt auf einem eigenen Prozessorkern, SPI mit 1,9 MHz,
  Ringpuffer für 4096 Messwerte. Verlorene Werte werden gezählt und angezeigt.
- **Weboberfläche** direkt vom Pico: Gewichtsanzeige, Live-Diagramm Zeit/Gewicht mit Min/Max-Band,
  Live-Statistik, Protokoll und Befehlszeile, auf **Deutsch oder Englisch** (Umschalter DE/EN). Erklärungen und
  Einstelltipps stehen in [help.de.md](help.de.md) (englisch: [help.md](help.md)).
- **Einrichtungs-Assistent** für die erste Inbetriebnahme: Sicherheitshinweise, WLAN, Waage kalibrieren, Antrieb
  einstellen, Richtung und Weg prüfen, Hub kalibrieren. Bediener sehen eine einfache Setzoberfläche; Diagnose und
  Befehlszeile erscheinen nur im Entwicklermodus.
- **Glättung** als gleitender Mittelwert über eine frei wählbare Zeit (0–60 s), unabhängig von der Datenrate.
- **Tara und Kalibrierung** mit Plausibilitätsprüfung (Empfindlichkeit in mV/V, Unsicherheit des Faktors).
- **Rauschanalyse**: Standardabweichung in Counts, µV und Gramm, effektive und rauschfreie Auflösung,
  Streuung nach Mittelung auf 10 SPS. Mit `nv` werden mehrere Datenraten automatisch verglichen.
- **Überwachung**: Warnung ab 100 % Nennlast, Alarm ab 120 % (LED), Erkennung eines übersteuerten ADC.
  Ein Sensorfehler (Messwert am Anschlag oder eingefroren) stoppt und sperrt jede Abwärtsfahrt.
- **MCP-Schnittstelle für KI-Agenten** (`POST /mcp`, nur lesend): Jeder Agent im eigenen Netz kann Status,
  technische Konfiguration, Diagnose der Messkette (Rauschen, Nullpunktdrift, Steifigkeit) sowie alle Lose und
  Presskurven abfragen und weiterverarbeiten. Siehe [KI-Agenten (MCP)](#ki-agenten-mcp).
- Einstellungen (Tara, Faktor, Glättung, Datenrate, Antrieb) bleiben im Flash gespeichert, stromausfallsicher
  in der Datei `/einst.bin` (LittleFS).

## Hardware

Die Elektronik sitzt auf der **Steuerplatine** in [`pcb/`](pcb/README.md) (KiCad 10, von JLCPCB bestückt): Der Pico
steckt auf Buchsenleisten, alles andere ist aufgelötet. Wägezelle, Treiber, Taster und Versorgung kommen an ihre
Klemmen. Stand: v1.0, gefertigt und im Einsatz – Fertigungsdaten, Bauteilwahl und Inbetriebnahme stehen in
[pcb/README.md](pcb/README.md).

| Teil | Typ / Wert |
|---|---|
| Mikrocontroller | Raspberry Pi Pico 2 WH (RP2350, ARM-Kerne, 4 MB Flash; mit Stiftleisten), steckt auf J6/J7 |
| ADC | ADS1256 auf der Platine, 8-MHz-Quarz, Referenz REF5025 (2,5 V), PGA 64 |
| Brückenspeisung | 5,00 V aus einem LT3042 (rauscharmer Linearregler) auf der Platine |
| Versorgung | 24 V DC (Netzteil des HB808C), auf der Platine 24 V → 6,5 V (Schaltregler) → 5 V |
| Wägezelle | 50 kg, Flachmembran, 350-Ω-Vollbrücke, 1,0–2,0 mV/V |
| Antrieb | Nema-23-Closed-Loop-Schrittmotor mit Treiber **HB808C**, Kugelgewindetrieb, Hub 45 mm |
| Rahmen | 3D-gedruckt, einteilig: Dateien, Druckeinstellungen und Zusammenbau in [3dprint/README.de.md](3dprint/README.de.md) |

Datenblattwerte der Teile und was sie für diesen Aufbau bedeuten: [docs/hardware.de.md](docs/hardware.de.md).

### Anschlüsse

Platine v1.0: alle Klemmen sind steckbare Schraubklemmen im Raster 3,81 mm (die Stecker werden lose mitbestellt).
Platine v1.1 (Entwurf, ungetestet – nicht bestellen): feste Schraubklemmen im Raster 5,0 mm (KF301, Adern 0,5–1,5 mm² / AWG 22–14; auf dünnere
Wägezellenadern Aderendhülsen crimpen), von JLCPCB eingelötet – J2 besteht aus drei Blöcken (J21–J23), J3 aus zwei
(J31/J32); Pinnummern und Signalnamen stehen auf der Platine. Pinnummern und Belegung sind bei beiden Versionen
gleich. Details: [pcb/README.md](pcb/README.md). Pin 1 ist auf der Platine markiert.

**J1 – Versorgung:** Hohlbuchse 5,5 × 2,1 mm, **Mitte = +24 V**, 30 V / 3 A. Geschützt durch PTC-Sicherung (0,5 A),
Verpolschutzdiode und TVS-Diode. Die Platine braucht deutlich unter 100 mA.

**J2 – Treiber HB808C** (gemeinsame Anode: die Platine legt 5 V an PUL+/DIR+/ENA+ und schaltet PUL−/DIR−/ENA− mit
MOSFETs gegen GND):

| J2 | Signal | HB808C | Pico |
|---|---|---|---|
| 1 | +5 V | PUL+ | |
| 2 | PUL (gegen GND geschaltet) | PUL− | GP2 |
| 3 | +5 V | DIR+ | |
| 4 | DIR (gegen GND geschaltet) | DIR− | GP3 |
| 5 | +5 V | ENA+ | |
| 6 | ENA (gegen GND geschaltet) | ENA− | GP4 |
| 7 | ALM (10 kΩ Pull-up an 3,3 V, 1 kΩ in Reihe) | ALM+ | GP5 |
| 8 | GND | ALM− | |

Ein High-Pegel am Pin schaltet den Optokoppler des Treibers ein: **`mp inv 0`** (Standard). ENA wird empfohlen
(`mp ena 1`: Opto an = Motor aus), ALM ist optional (`mp alm 1` bzw. `2`).

**J3 – Wägezelle:**

| J3 | Signal | Ader (übliche Farbe) |
|---|---|---|
| 1 | +5,00 V Speisung (LT3042) | rot (EXC+) |
| 2 | GND | schwarz (EXC−) |
| 3 | Signal + → AIN0 | grün (SIG+) |
| 4 | Signal − → AIN1 | weiß (SIG−) |
| 5 | GND | Schirm |

Messung differenziell AIN0–AIN1 hinter einem RC-Filter (100 Ω, 10 nF differenziell, 1 nF nach GND), Eingangspuffer
an, PGA 64: Messbereich ±78,125 mV, 1 Count = 9,313 nV. Fällt der Messwert bei Belastung, Grün und Weiß tauschen.

**J4 – Taster** (Schließer gegen GND; auf der Platine je 10 kΩ Pull-up, 1 kΩ in Reihe und 100 nF):

| J4 | Signal | Pico | Funktion |
|---|---|---|---|
| 1 | START | GP6 | startet eine Pressung (wenn alles bereit ist) |
| 2 | STOPP | GP7 | hält sofort an (Software, **kein** Not-Aus) |
| 3 | GND | | gemeinsamer Rückleiter |

START und STOPP beim Einschalten gedrückt halten öffnet den WLAN-Einrichtungs-Hotspot.

**J5 – Erweiterung** (Stiftleiste 2,54 mm): 1 = 3,3 V, 2 = GP10, 3 = GP11, 4 = GP26, 5 = GP27, 6 = GND. GP10/GP11
sind die Eingänge des Encoder-Tests `enc` (Encoder EA+ / EB+, je über Spannungsteiler 10 kΩ / 20 kΩ nach GND, weil
der Encoder 5 V liefert; GND an EGND; nach dem Test wieder abklemmen). GP26/GP27 sind frei.

**USB** am Pico: Firmware hochladen und serieller Monitor. Im Betrieb nicht nötig.

**LEDs** (Platine v1.1, Entwurf, ungetestet): blau = 5 V und 5VA (Analogversorgung) vorhanden. Fünf lila Status-LEDs rechts neben dem
Pico, aktiv low (Anode an 5 V, Kathode über 1 kΩ an den Pin): PRESSE (GP14), SENSOR (GP13), ALARM (GP12),
MOTOR (GP9), WLAN (GP8). Die Firmware steuert sie noch nicht an (geplant, siehe `TODO.md`); bis dahin bleiben sie
aus. Platine v1.0 hat nur eine weiße Power-LED.

Alle Pins stehen nur in `src/config.h`: SPI0 zum ADS1256 an GP16 (DOUT), GP17 (CS), GP18 (SCLK), GP19 (DIN),
DRDY an GP20, PDWN an GP21.

### Antrieb

Nema-23-Closed-Loop-Schrittmotor mit Treiber **HB808C** (PUL/DIR, 24–80 V), Hub 45 mm, „ab“ = Rechtslauf. Die 24 V
liegen am unteren Ende des Treiberbereichs (weniger Drehmoment bei hoher Drehzahl). Einstellungen des Treibers
(DIP-Schalter, Encoderkabel): [docs/hardware.de.md](docs/hardware.de.md).

Ein Nema 23 an einer Spindel kann ein Vielfaches der 50 kg Nennlast drücken. Die Kraftgrenze im Pico ist schnell,
ersetzt aber keinen **Not-Aus** und keinen mechanischen Anschlag.

**Not-Aus (Pflicht für den Betrieb):** Der STOPP-Taster an J4 wird von der Firmware abgefragt. Hängt die Firmware
oder ist Kern 1 gerade mit dem ADC beschäftigt (Selbstkalibrierung, bis ca. 3 s), wirkt er nicht. Ein Not-Aus muss
deshalb **fest verdrahtet** und unabhängig vom Pico sein (EN ISO 13850, Auslegung nach EN ISO 13849-1):

- Not-Aus-Taster (rastend, Öffner, zwangsöffnend) in Reihe mit der Spule eines Sicherheitsrelais bzw. Schützes.
- Das Schütz trennt die Versorgung des HB808C. Die Steuerplatine hängt **vor** dem Schütz, misst also weiter und
  meldet den Stopp.
- Zusätzlich den Treiber über ENA sperren, damit er auch bei klebendem Schütz aus ist: Mit `mp ena 1` ist der Motor
  aus, solange der ENA-Optokoppler an ist; ein Öffner-(Spiegel-)Kontakt des Schützes gehört deshalb zwischen
  HB808C ENA− und GND (J2 Pin 8) – er schließt, wenn das Schütz abfällt. **Keinen** Öffner in die ENA+-Leitung
  legen: Öffnet er, geht der Optokoppler aus und der Motor wird freigegeben.
- Nach dem Entriegeln darf der Motor nicht von selbst anlaufen: Das Schütz zieht erst über einen separaten
  Freigabe-Taster wieder an (Selbsthaltung). Danach Hub neu kalibrieren, die Position ist unbekannt.
- Ohne ENA erinnert die Firmware bei der ersten Fahrt nach dem Einschalten daran.

**Für wenig Rauschen:** Für die Wägezelle ein geschirmtes 4-adriges Kabel mit Schirm an J3 Pin 5 verwenden und es
getrennt vom Motorkabel und vom Treiber führen. Den Einfluss des WLAN-Funks kannst du mit `wifi off` / `wifi on` und
einem Rauschvergleich messen.

## Software einrichten

Um die Firmware nur aufzuspielen oder zu aktualisieren, braucht man keine Arduino IDE: siehe
[Firmware aufspielen (UF2)](#firmware-aufspielen-uf2). Die folgenden Schritte übersetzen sie selbst (Entwicklung).

1. **Arduino IDE** installieren und den Core **„Raspberry Pi Pico/RP2040/RP2350“ von Earle Philhower**
   über den Boardverwalter hinzufügen (entwickelt mit Version 6.4.0). Weitere Bibliotheken sind nicht nötig.
2. Repository klonen. Der Ordner muss weiterhin `OpenSmartPress` heißen, damit die Arduino IDE
   den Sketch öffnet.
   ```
   git clone https://github.com/EggCe/OpenSmartPress.git
   ```
3. *Optional (Entwicklung):* `wifi_credentials.example.h` nach **`wifi_credentials.h`** kopieren und SSID und Passwort
   eintragen (nur 2,4-GHz-Netze). Diese Datei wird nicht ins Repository übernommen; sie gilt nur, solange keine
   Zugangsdaten über die Seite `/wifi` gespeichert sind. Ohne sie startet die Waage im Einrichtungs-Hotspot
   (siehe [WLAN einrichten](#wlan-einrichten)).
4. `OpenSmartPress.ino` öffnen, Board **„Raspberry Pi Pico 2W“**, unter *Werkzeuge → CPU Architecture*
   **„ARM“** und unter *Werkzeuge → Flash Size* **„4MB (Sketch: 2MB, FS: 2MB)“** wählen, dann hochladen
   (ein anderes Board oder RISC-V bricht das Übersetzen mit einer Meldung ab). Im Dateisystem liegen die
   Sitzungen. Mit arduino-cli:
   ```
   arduino-cli compile --upload -p COM5 --fqbn rp2040:rp2040:rpipico2w:arch=arm,flash=4194304_2097152 .
   ```
5. Seriellen Monitor öffnen (Zeilenende „Neue Zeile“). Nach dem Start erscheint die Adresse der Weboberfläche:
   ```
   # Wi-Fi connected: http://192.168.x.x  or http://opensmartpress.local
   ```
   Ohne Zugangsdaten erscheint stattdessen der Name des Einrichtungs-Hotspots.

Meldungen im seriellen Monitor und Befehle sind englisch. Die deutschen Befehle früherer Firmware gelten nicht mehr;
alte und neue Namen stehen im [Glossar](docs/glossary.md#commands-of-earlier-firmware).

### Firmware aufspielen (UF2)

Jedes [Release auf GitHub](https://github.com/EggCe/OpenSmartPress/releases) enthält die fertige Firmware als `opensmartpress-<version>-pico2w.uf2`, übersetzt
von der GitHub-Action mit den Board-Einstellungen oben und ohne `wifi_credentials.h`.

1. Die `.uf2`-Datei herunterladen (optional: SHA-256 mit der `.sha256`-Datei daneben vergleichen).
2. Der Antrieb muss stehen. Solange der Pico im BOOTSEL-Modus ist oder neu startet, steuert die Firmware die
   Ausgänge zum HB808C nicht – auch der STOPP-Taster wird nicht gelesen. Am sichersten: 24 V des Treibers aus.
3. **BOOTSEL**-Taste am Pico gedrückt halten, per USB mit dem PC verbinden, Taste loslassen. Ein Laufwerk
   **RP2350** erscheint.
4. Die `.uf2`-Datei auf dieses Laufwerk ziehen. Der Pico schreibt sie und startet von selbst neu (das Laufwerk
   verschwindet).
5. Version prüfen: Weboberfläche *Einstellungen › Firmware*, serieller Befehl `i` oder Schlüssel `fw` der
   `#CFG`-Zeile.

Lose, Einstellungen und WLAN-Zugangsdaten liegen im Dateisystem-Teil des Flashs, den eine UF2-Datei nicht
berührt, solange die Flash-Aufteilung („4MB (Sketch: 2MB, FS: 2MB)“) gleich bleibt. An der Hardware ist das noch
nicht geprüft – wichtige Lose vorher exportieren (Archiv `.wza`).

Eine lokal übersetzte Firmware meldet die Version `dev`; Builds der GitHub-Action aus gewöhnlichen Commits melden
`dev-<commit>` und lassen sich als Artefakt des Action-Laufs herunterladen.

## Bedienung

### Weboberfläche

| Adresse | Inhalt |
|---|---|
| `http://opensmartpress.local/` | **Hauptseite** mit drei Ansichten: **Setzen** (Setzkurve, Ergebnis der letzten Patrone, Bereitschaft, START/STOPP, Patronen), **Auswertung** (Sortierung, Verteilung, v0, Serien, Trend, Statistik, Ladedaten, Lose vergleichen und verwalten), **Einstellungen** (Einrichtung, Setzablauf, Auswertung, Darstellung, WLAN, Entwicklermodus; im Entwicklermodus zusätzlich Simulation und Protokoll mit Befehlszeile). `/presse` zeigt dieselbe Seite. |
| `http://opensmartpress.local/setup` | **Einrichtungs-Assistent** (erste Inbetriebnahme, Einstellungen › Einrichtung starten): Sicherheit, WLAN, Waage, Antrieb, Antrieb prüfen, Hub |
| `http://opensmartpress.local/device` | **Waage & Antrieb** (Service, **nur im Entwicklermodus**): Live-Waage mit Verlauf, Datenrate, Glättung, Rauschtests, Tippbetrieb, Hub kalibrieren, Steifigkeitsprüfung, Protokoll |
| `http://opensmartpress.local/wifi` | WLAN einrichten: Netz suchen, Zugangsdaten, Gerätename, Hotspot (Einstellungen › WLAN) |

Funktioniert `opensmartpress.local` nicht, die IP-Adresse aus dem seriellen Monitor verwenden. Die Seiten liegen
im Flash des Pico und brauchen kein Internet. Der Knopf „Hilfe“ öffnet [help.de.md](help.de.md) (englisch
[help.md](help.md)) auf GitHub (dafür ist Internet nötig): alle Regler und Kennzahlen erklärt, Einstelltipps,
Kalibrierablauf.

Die Oberfläche spricht die Sprache des Wiederladens: eine Pressung heißt **Patrone**, eine Sitzung **Los**, das
Werkzeug **Matrize**, die mittlere Plateaukraft **Halsdruck**, die Einführspitze **Losbrechkraft**; Hersteller-Lose von
Geschoss und Hülse heißen **Charge**. Befehle, Protokoll und Dateiformate behalten die technischen Namen
(`batch`, `press`).

**Sprache und Farbschema:** Oben rechts schalten **DE / EN** die Sprache und Sonne/Mond zwischen **hell** und
**dunkel** um; unter Einstellungen › Darstellung gibt es zusätzlich „System“ (folgt Laptop/Tablet, Standard). Beides
wird im Browser gespeichert und gilt für alle Seiten; ohne Sprachwahl entscheidet die Browsersprache. Umgeschaltet
wird sofort ohne Neuladen, also auch während der Antrieb fährt. Zahlen- und Datumsformat folgen der Sprache, ebenso
die CSV-Exporte des Browsers (Deutsch: `;` und Dezimalkomma, Englisch: `,` und Dezimalpunkt). Protokoll
und Rückmeldungen des Pico sind immer englisch; der Los-Export des Pico (`/batch/export`) hat in beiden Sprachen englische Spaltennamen.

Gedacht für Laptop oder Tablet am Ladetisch (ab etwa 1180 px Breite passt die Ansicht Setzen ohne Scrollen auf einen
Bildschirm, auf Touch-Geräten sind alle Bedienflächen mindestens 48 px hoch); auf dem Handy stapeln sich die Karten.
Kein Zugriffsschutz. Solange der Antrieb fährt, steht unten eine STOPP-Leiste; Antworten und Fehler des Pico
erscheinen kurz unten rechts; ohne Verbindung sperrt ein roter Balken die Befehlsknöpfe (außer STOPP).

**Setzen – Setzkurve, Ergebnis, Bereitschaft und START** (Los mit 10 Patronen, ausgerichtet ab Kontakt, mit
Halsdruck-Fenster, Plateau-Gerade und den Kennwerten einer Patrone):

![Setzen: Setzkurve, Ergebnis und START](docs/press-view.png)

**Setzen – Patronen-Tabelle und Details der gewählten Patrone** (Klasse, Hülse, v0, CBTO, Bemerkung, Kennwerte mit
Abweichung zum Mittel):

![Setzen: Patronen-Tabelle und Details](docs/stats-view.png)

**Einstellungen – Setzablauf, Auswertung, Darstellung und Simulation** (heller Modus):

![Einstellungen im hellen Modus](docs/settings-view.png)

**Auswertung – Sortierung, Verteilung, „Lohnt das Sortieren?“ (Halsdruck ↔ v0) und Serien:**

![Auswertung: Sortierung, Verteilung und Serien](docs/eval-view-1.png)

**Auswertung – Trend über die Patronen und Statistik des Loses:**

![Auswertung: Trend und Statistik](docs/eval-view-2.png)

**Waage & Antrieb (Entwicklermodus) – Live-Waage, Verlauf und Antrieb:**

![Waage & Antrieb](docs/weight-view.png)

**Empfohlene Grundeinstellung zum Wiegen:** 2000 SPS, Glättung 0,5 s, Statistik 2–5 s.

### Erste Inbetriebnahme (Einrichtungs-Assistent)

1. **WLAN:** Ohne Zugangsdaten öffnet die Waage ihren Einrichtungs-Hotspot (siehe [WLAN einrichten](#wlan-einrichten)).
   Nach dem Verbinden zeigt die WLAN-Seite die Adresse, die man aus dem eigenen Netz öffnet.
2. Solange die Einrichtung nicht abgeschlossen ist, öffnet die Hauptseite von selbst den **Einrichtungs-Assistenten**
   `/setup` (nicht im Entwicklermodus; „Später“ schließt ihn für diesen Browser-Tab – das Setzen sperrt die
   Firmware ohnehin):
   - **Sicherheit:** Hinweise bestätigen (fest verdrahteter Not-Aus, keine Patrone, Hände aus dem Pressbereich).
     Jeder Schritt, der den Antrieb bewegt, fragt zusätzlich seine eigene Checkliste ab.
   - **Waage:** Datenrate 2000 SPS, Tara, Prüfgewicht (`k <g>`), Nullkontrolle, Speichern. Der Antrieb fährt erst
     mit kalibrierter Waage.
   - **Antrieb:** Pulse pro Umdrehung (DIP-Schalter des HB808C), Spindelsteigung und Übersetzung → Schritte pro mm,
     nutzbarer Hub, Maximalkraft, ENA und ALM.
   - **Antrieb prüfen:** 2 mm aufwärts – Richtung bestätigen (sonst wird `mp dir` umgestellt), 10 mm aufwärts – Weg
     nachmessen (sonst werden die Schritte pro mm korrigiert), danach `setup drive ok`. Ohne diese Bestätigung
     verweigert die Firmware Hub-Kalibrierung und Setzen; eine Änderung von `mp spmm`, `dir` oder `inv` setzt sie zurück.
   - **Hub:** Endpunkt kalibrieren (`mot cal`) mit Rückstellweg (`mp calreturn`).
   - **Fertig:** `setup done`, mit `s` gespeichert.
3. Nach Änderungen an Wägezelle, Antrieb oder Mechanik erneut über Einstellungen › **Einrichtung starten**.

Der **Entwicklermodus** (Einstellungen › Entwicklermodus, je Browser gespeichert) zeigt die Simulation, die Seite
Waage & Antrieb (`/device`) und das Protokoll mit Befehlszeile. Ohne ihn bleiben sie verborgen; `/device` leitet zu
den Einstellungen um.

### WLAN einrichten

Die Zugangsdaten werden ohne neue Firmware eingestellt und liegen in `/wlan.bin` im Flash (bleiben bei
Firmware-Updates erhalten).

1. Hat die Waage keine Zugangsdaten, öffnet sie beim Einschalten das **offene WLAN `OpenSmartPress-XXXX`**
   (XXXX = Ende der MAC-Adresse). Dasselbe passiert, wenn das eingestellte Netz seit dem Einschalten 2 Minuten
   lang nicht erreichbar war, wenn beim Einschalten **START und STOPP gleichzeitig gedrückt** sind, oder mit
   `wifi hotspot` bzw. dem Knopf „Hotspot öffnen“ auf der Seite `/wifi`.
2. Handy oder Laptop mit `OpenSmartPress-XXXX` verbinden. Die Einrichtungsseite öffnet sich von selbst
   (Anmeldeseite); sonst `http://192.168.42.1/wifi` aufrufen (die Adresse steht auch im seriellen Monitor).
3. **Netze suchen**, Netz antippen, Passwort eingeben, optional einen Gerätenamen (z. B. `presse-2`, dann
   `http://presse-2.local`; nötig, wenn mehrere Waagen im selben Netz sind), **Speichern und verbinden**.
4. Steht die Verbindung, zeigt die Seite die neue Adresse und der Hotspot schließt nach 60 s. Danach das Handy
   wieder mit dem eigenen WLAN verbinden. Klappt es nicht (Passwort falsch, Netz nicht gefunden), bleibt der
   Hotspot offen und die Seite zeigt den Grund. Von Hand geöffnet (Tasten, `wifi hotspot`, Knopf) bleibt er
   offen, bis neue Zugangsdaten gespeichert sind oder er geschlossen wird; bei bestehender Verbindung schließt
   er spätestens nach 10 min ohne Gerät im Hotspot.

Über den Hotspot ist **nur die WLAN-Seite** erreichbar, die übrigen Seiten nicht (jede andere Adresse wird auf
`/wifi` umgeleitet). Der Hotspot ist offen, also ohne Passwort: Solange er offen ist, kann jeder in Funkreichweite
die Zugangsdaten ändern. Er läuft deshalb nur zur Einrichtung. Ändern lässt sich das Netz auch später im
eingestellten Netz über `/wifi`; ist das neue Netz 2 Minuten lang nicht erreichbar, öffnet sich wieder der
Hotspot. Über USB geht es ohne Hotspot: `wifi ssid <SSID>`, `wifi pw <Passwort>`, `wifi ok`.

Ein Verbindungsversuch hält Kern 0 bis zu einige Sekunden an. Er läuft daher nie, während der Antrieb fährt, und
bei offenem Hotspot nur, solange kein Gerät mit dem Hotspot verbunden ist.

### Erste Schritte über USB (ohne Assistent)

1. Gerät 15–30 Minuten warmlaufen lassen.
2. Zelle entlasten, **Tara** drücken (oder `t`).
3. Bekanntes Gewicht mittig auflegen, möglichst 5 kg oder mehr, dann kalibrieren: `k 5000 10000`
   (Gewicht in Gramm, Anzahl Messwerte).
4. Mit `s` speichern.

### Befehle

Im Eingabefeld der Weboberfläche oder im seriellen Monitor. `h` zeigt alle Befehle.

| Befehl | Funktion |
|---|---|
| `t [n]` | Tara aus n Messwerten |
| `k <g> [n]` | Kalibrieren mit bekanntem Gewicht in Gramm |
| `f <c/g>` | Kalibrierfaktor direkt setzen (Counts pro Gramm) |
| `r <sps>` | Datenrate (Stufe bei 7,68 MHz; mit dem 8-MHz-Quarz der Steuerplatine × 1,0417, z. B. 2000 → 2083 SPS): 2.5 5 10 15 25 30 50 60 100 500 1000 2000 3750 7500 15000 30000 |
| `fl <s>` | Glättung in Sekunden (0 = aus) |
| `ws <s>` | Dauer der Live-Statistik im Web |
| `n [n]` | Rauschanalyse |
| `nv [s] [sps …]` | Rauschvergleich mehrerer Datenraten |
| `m <0..4>` | USB-Ausgabe: 0 aus, 1 lesbar, 2 CSV, 3 Arduino-Plotter, 4 binär |
| `cfg` | `#CFG`-Zeile (Umrechnungsgrößen) senden |
| `wifi [on\|off]` | WLAN-Status bzw. ein-/ausschalten |
| `wifi ssid <SSID>` / `wifi pw <Passwort>` / `wifi name <name>` / `wifi ok` | WLAN-Zugangsdaten vorbereiten (Groß-/Kleinschreibung zählt, Leerzeichen erlaubt; `wifi pw` ohne Wert = offenes Netz) und mit `wifi ok` speichern und verbinden |
| `wifi hotspot [off]` | Einrichtungs-Hotspot öffnen bzw. schließen |
| `wifi forget yes` | WLAN-Zugangsdaten löschen, Hotspot öffnen |
| `wd` / `wd test 0\|1` | Watchdog-Status / Kern 0 bzw. 1 zum Test aufhängen (löst Neustart aus) |
| `enc` / `enc 0` / `enc off` | Encoder-Test: Quadratur an GP10/GP11 mitzählen (1 Umdrehung = 4 × Strichzahl) / Zähler null / beenden |
| `i` / `d` / `c` | Status / Register des ADS1256 / Selbstkalibrierung des ADC |
| `s` | Einstellungen im Flash speichern |
| `x` | Laufenden Auftrag abbrechen |
| `init` | ADS1256 neu initialisieren |
| `w yes` | Werkseinstellungen (löscht Tara und Kalibrierung) |

### Antrieb einrichten und Endpunkt kalibrieren

1. `mp spmm <Schritte pro mm>` setzen (Mikroschritte pro Umdrehung × Übersetzung / Spindelsteigung, z. B. 320).
   Vorher bewegt sich der Motor nicht.
2. Waage kalibriert, Datenrate 2000 SPS. Unter 500 SPS oder ohne kalibrierten Faktor fährt der Antrieb nicht.
3. Richtung prüfen: `mot down 1` muss nach unten fahren, sonst `mp dir 0`/`1`. Weg mit `mot down 10` nachmessen.
4. Erste Fahrten mit kleiner Kraftgrenze: `mp fmax 2000`. Stimmen Richtung und Weg: `setup drive ok`, mit `s`
   speichern. Ohne das werden `mot cal` und Setzen verweigert (der Einrichtungs-Assistent führt durch diese Prüfung);
   eine spätere Änderung von `mp spmm`, `dir` oder `inv` setzt sie zurück.
5. **Endpunkt-Kalibrierung** (Hub kalibrieren) mit dem Webknopf oder `mot cal`, Werkzeug liegt auf der Zelle:
   - langsam abwärts, bis die Last um mehr als 100 g steigt: **Werkzeug-Endpunkt** = neuer Nullpunkt,
   - weiter bis Kontakt + 10 Schritte oder bis 50 kg (was zuerst kommt): **tatsächlicher Endpunkt**,
   - zurück zur Startposition bzw. mit `mp calreturn <mm>` auf so viele mm über den Werkzeug-Endpunkt
     (0 = Startposition, höchstens der nutzbare Hub `mp stroke`, auch über der Startposition); Kontakttiefe, Endpunkt, Kraft und Steifigkeit stehen im Protokoll.

Während jeder Abwärtsfahrt prüft Kern 1 jeden Messwert im ADC-Interrupt und stoppt innerhalb eines Schritts.
Stopp jederzeit mit `x`, der Esc-Taste im Browser, dem STOPP-Knopf oder dem STOPP-Taster.

| Befehl | Funktion |
|---|---|
| `mot` | Status, Position, letzte Kalibrierung |
| `mot cal` | Endpunkt-Kalibrierung (Hub kalibrieren) |
| `mot down <mm>` / `mot up <mm>` / `mot s <n>` | Tippbetrieb |
| `mot zero` / `mot on` / `mot off` | Position 0 setzen, Motorstrom ein/aus |
| `mot stop` | anhalten (auch `x` und STOPP-Taster) |
| `mp` / `mp <name> <wert>` | Parameter anzeigen/setzen: `spmm dir inv ena alm vsearch vjog acc stroke over contact fmax calreturn approach vpress vapproach vreturn hold compl diestop stopforce` |
| `setup` | Stand der Einrichtung (WLAN, Waage, Antrieb, Antrieb geprüft, Hub, abgeschlossen) |
| `setup drive ok` | Richtung und Weg des Antriebs als geprüft markieren (nötig für `mot cal` und Setzen; danach `s`) |
| `setup done` / `setup reset` | Einrichtung abschließen (nur wenn alles erledigt ist) / zurücksetzen (Assistent und Antriebsprüfung neu); danach `s` |

### Pressen (Produktion)

Auf der Hauptseite `http://opensmartpress.local/` (Ansicht Setzen):

Die Bereitschaft steht rechts als Checkliste; ist etwas offen, ist START gesperrt und der Grund steht darunter.
Bei der ersten Inbetriebnahme führt der Einrichtungs-Assistent (Einstellungen › Einrichtung starten, `/setup`) einmal durch alles.

1. **Matrize einsetzen und tarieren** – das Gewicht der Matrize wird abgezogen.
2. **Hub kalibrieren** (ohne Patrone, nach jedem Einschalten nötig): Matrizen-Endpunkt = Weg 0, dazu der
   tatsächliche Endpunkt (Kontakt + `over` Schritte bzw. `fmax`).
3. **Los wählen oder anlegen** (Knopf „Los“ oben in der Kopfleiste; intern eine Sitzung).
4. **Patrone einsetzen, START** (Knopf auf der Seite, START-Taster oder `press`): mit `vapproach` (Standard 3 mm/s) bis `approach` mm (Standard 5,
   höchstens 45 mm, so knapp über dem Werkstück wie möglich) über dem
   Werkzeug-Endpunkt, mit `vpress` bis zum **kalibrierten Endpunkt** (früher bei `fmax`), `hold` ms halten, mit `vreturn` (Standard 3 mm/s) zurück.
   Mit **Nachgiebigkeitsausgleich** (`mp compl <µm/N>`, Wert aus der Steifigkeitsprüfung) liegt der Endpunkt um die
   Durchbiegung des Rahmens bei der aktuellen Kraft tiefer (Nachgiebigkeit × (Kraft − Kraft beim Kalibrieren)), damit
   jede Patrone bis zum Endpunkt der Matrize gesetzt wird; ein Anschlag der Matrize (Kraft steigt so steil wie am
   Rahmen) beendet das Setzen früher.
   Für Matrizen, deren Kappe das Setzen mechanisch beendet, setzt **`mp diestop 1`** bis zu diesem erkannten Anschlag (bis
   0,5 mm hinter den Endpunkt); danach drückt sie um `mp stopforce <g>` nach (Standard 9000 g); eine Pressung ohne erkannten Anschlag bekommt den Status „not seated“ (nicht aufgesessen)
   und zählt nicht in der Statistik.

Jede Pressung wird als Kurve **Kraft über Weg** gezeichnet und sofort im Flash gespeichert (ca. 200 Pressungen).
Alle Pressungen einer Sitzung liegen übereinander; ein Klick auf eine Kurve oder Tabellenzeile zeigt Spitzenkraft,
Endkraft, Kontakt, Presstiefe, mittlere Kraft, Standardabweichung, Spannweite, Pressarbeit und Zeiten, jeweils mit
Abweichung zum Mittel der Sitzung. Die Sitzungsstatistik fasst Mittel, σ und Spannweite aller Kennwerte zusammen.
Sitzungen lassen sich anlegen, öffnen, umbenennen, löschen und als **CSV** (Excel: Semikolon, Dezimalkomma) oder
**JSON** exportieren. Abgebrochene Pressungen werden markiert gespeichert und zählen nicht zur Statistik.
Wird der Speicher knapp, sichert **Archiv** ein Los verlustfrei als `.wza`-Datei auf dem PC; danach kann es gelöscht
und später mit **Los-Archiv importieren …** (auch auf einem anderen Pico) wieder eingespielt werden.
**Zusatzdaten importieren …** übernimmt Notizen, v0 und Bemerkungen vom Schießstand in ihr Los (Datei des
Smartphone-Begleiters, Dreiwege-Abgleich mit dem aktuellen Stand des Loses; siehe [companion/README.de.md](companion/README.de.md)).
**Auswertung** (im Browser aus den gespeicherten Kurven, Einstellungen auf der Seite):
Kurven wahlweise **ab Kontakt** ausgerichtet; **Fügekraft** ohne den Anschlag am Endpunkt; **Einführspitze**;
**Plateau-Gerade** im einstellbaren Fenster (Steigung, Achsenabschnitt, **Laufruhe** = Streuung um die Gerade, Arbeit);
**größter Kraftabfall** mit Markierung **Rissverdacht** (Standard ab 5 % in 0,05 mm); **Kraft in Wegfenstern** ab
Kontakt; **Trenddiagramm** eines Kennwerts über die Pressungen mit ±3σ. „Auswertung als CSV“ exportiert alles.
Für das **Geschosssetzen** (Wiederladen): mittlere Kraft im Plateau, Kompression (gepresstes Pulver), Kraftabbau beim
Halten, Durchbiegung des Rahmens; **Sortierung** in Klasse A / B / Ausschuss um den Median oder einen Sollwert mit
großer Anzeige der letzten Pressung und Ton bei Ausschuss; Verteilung, Serien, Median/MAD/ES/Cpk; Hülsennummern,
v0, CBTO und Flieger je Patrone, Ladedaten je Sitzung; **Chronograph-Import** (CSV) mit Korrelation Kennwert ↔ v0;
**Vergleich zweier Sitzungen** (mittlere Kurven, Welch-t- und F-Test). Details in
[help.de.md](help.de.md#wiederladen-geschosse-setzen).
In der Simulation haben die Kurven eine Einführspitze, und etwa jede zwölfte Pressung bekommt einen Riss.

Die **Krafteinheit** ist über dem Diagramm und unter Einstellungen › Darstellung wählbar (**N, kg, lbs**) und gilt für Diagramm, Kennwerte, Statistik und
den CSV-Export; der Browser merkt sich die Wahl. Gespeichert wird immer in N, der JSON-Export bleibt in N.
Mit **Achsen …** lassen sich Bereich (Auto oder fest von/bis) und Raster (Abstand der Gitterlinien) für Weg und
Kraft getrennt einstellen.

**Auflösung der Kurve:** Der Pico speichert höchstens 1984 Wegabschnitte über den Pressweg (Kraft je Abschnitt
gemittelt). Ist die Hauptseite während der Pressung offen, holt der Browser zusätzlich **jeden einzelnen Messwert**
(`GET /press/raw`, alle 100 ms; Puffer im Pico 16384 Werte ≈ 8 s bei 2000 SPS) und speichert ihn in seiner
IndexedDB. Daraus entsteht eine Kurve mit einem Punkt je Motorschritt (z. B. 1,25 µm bei 800 Schritten/mm), die für
die ausgewählte Kurve, die Auswertung und den Download „Rohdaten CSV“ (Zeit, Weg, Kraft, Phase inkl. Haltezeit)
benutzt wird. Pressungen mit Rohdaten sind in der Tabelle mit **R** markiert. Ohne Rohdaten (Seite war zu,
WLAN-Lücke länger als der Puffer, anderer Browser) gilt die Pico-Kurve. Details in [help.de.md](help.de.md#auflösung-der-kurve).

**Simulation ohne Motor:** `sim on` (oder Schalter unter Einstellungen › Simulation). Die Schrittimpulse laufen ins Leere, die
Position zählt trotzdem; die Kraft wird aus der Position berechnet: ein virtuelles Werkzeug (Standard 15 mm unter
der aktuellen Position) und je Pressung ein virtuelles Werkstück (Standard 3 mm hoch) mit zufälliger Spitzenkraft
(Standard **25–35 kg**) plus Rauschen. Alle Werte (Pressgeschwindigkeit, Werkzeugabstand, Fügeweg, Kraftbereich,
Rauschen, Rissquote, Einführspitze) lassen sich im Fenster **„Parameter …“** neben dem Schalter einstellen oder mit
`sim par` / `sim <name> <wert>`; der Browser merkt sie sich, der Pico nur bis zum Neustart. ADC und Wägezelle müssen angeschlossen sein (sie geben den Takt vor),
`mp spmm` muss gesetzt sein, eine Kalibrierung der Waage ist nicht nötig. Danach wie gewohnt Hub kalibrieren und
pressen. Simulierte Pressungen sind in Tabelle und Export markiert. Die
Simulation ist nach jedem Neustart aus.

Voraussetzungen für START: ADC misst mit mindestens 500 SPS, Waage kalibriert, Hub seit dem Einschalten kalibriert,
Sitzung aktiv, genug Speicher, Antrieb steht über dem Endpunkt. Fehlt etwas, nennt die Seite den Grund.

| Befehl | Funktion |
|---|---|
| `press` / `press x` | Pressung starten / abbrechen |
| `sim on` / `sim off` | Simulation ohne Motor (siehe unten) |
| `sim par` / `sim <name> <wert>` | Simulationsparameter: `tool path fmin fmax noise crack peak` |
| `batch` | Sitzungen und Speicherbelegung anzeigen |
| `batch new <Name>` / `batch select <Nr>` / `batch close` | Sitzung anlegen / öffnen / schließen |
| `batch delete <Nr> yes` | Sitzung löschen |
| `batch delpress <Nr> yes` | einzelne Pressung der aktiven Sitzung löschen (auch per Knopf in den Details der Patrone) |
| `mp approach <mm>` / `mp vpress <mm/s>` / `mp hold <ms>` | Anfahrpunkt (0–45 mm, Standard 5), Pressgeschwindigkeit, Haltezeit (danach `s`) |
| `mp vapproach <mm/s>` / `mp vreturn <mm/s>` | Pressen: Anfahrt bis zum Anfahrpunkt und Rückfahrt (0,1–50 mm/s, Standard je 3) |

### Steifigkeitsprüfung bis 20 kg

Im Browser: Knopf **„Steifigkeit prüfen …“** unter Waage & Antrieb (`/device`, Karte Antrieb), siehe
[help.de.md](help.de.md#steifigkeit-prüfen). Der Antrieb belastet die Zelle schrittweise bis zur Zielkraft
(Standard 20 kg) und wieder zurück, Werkzeug auf der Zelle, **ohne Werkstück**. Ausgabe: Steifigkeit in kg/mm,
Linearität, Hysterese (Be- gegen Entlastung) und Nullpunktrückkehr. Die Belastungskurve (aus dem Browser übernommen
oder als CSV geladen) nutzt die Hauptseite, um die Nachgiebigkeit der Maschine vom Weg abzuziehen (Karte Auswertung,
„Nachgiebigkeit abziehen“).

Nach jeder vollständigen Prüfung speichert die Seite das Ergebnis außerdem auf dem Pico (`POST /stiffness` →
`/steif.json`, die vorige wird ersetzt); das MCP-Werkzeug `measurement_diagnosis` meldet es. Aufbau (Einheiten g und mm,
vom Browser geschrieben, der Pico prüft nur den Rahmen `{ }` und die Größe ≤ 12 KB):

```
{"v":2, "time":<Unix-s>,
 "settings":{"target_g","points","distance_mm","settle_s","spmm","factor","sps"},
 "result":{"k_g_mm","peak_g","x_peak_mm","r2","lin_percent","hyst_percent","zero_g","n","x0_mm","xa_mm","xb_mm"},
 "columns":["phase","path_mm","force_g","spread_g"], "points":[["zero|loading|unloading", mm, g, g], …]}
```

### KI-Agenten (MCP)

Der Pico stellt unter `http://<IP-Adresse>/mcp` (auch `http://opensmartpress.local/mcp`) einen
[MCP](https://modelcontextprotocol.io)-Server bereit. Jeder KI-Agent mit MCP-Unterstützung im selben Netz kann damit
alle Daten lesen und weiterverarbeiten: Trends, Zusammenhang Halsdruck ↔ Mündungsgeschwindigkeit, Ausreißer, Zustand
der Messkette. Die IP-Adresse zeigt die WLAN-Seite und das Werkzeug `device_status`; sie ist nötig, wenn der Rechner
des Agenten `.local`-Namen nicht auflöst.

Übertragung: MCP „Streamable HTTP“, zustandslos, JSON-RPC 2.0 per `POST`; jede Antwort ist `application/json` (kein
SSE-Strom, `GET /mcp` → 405). Protokollversionen 2024-11-05 bis 2025-11-25. Ergebnisse der Werkzeuge sind JSON als
Text; die Feldnamen sind englisch (wie im JSON-Export), nur die gespeicherten Zusatzdaten behalten ihre deutschen Schlüssel. Die `instructions` des Servers erklären dem Agenten Begriffe
und Einheiten.

| Werkzeug | Inhalt |
|---|---|
| `device_status` | Firmware-Version und Übersetzungsdatum, Bereitschaft (sonst Grund), Zustand des Antriebs, Position, aktuelle Kraft, Sensorwächter, Simulation, Einrichtung, Hub kalibriert, aktives Los, Speicher, WLAN |
| `device_config` | technische Parameter: ADC (Takt, Datenrate, PGA, µV/Count), Waage (Tara, Faktor, Empfindlichkeit in mV/V, Auflösung N/Count, Glättung, Grenzen), Antrieb, Hub-Kalibrierung, Pressvorgang, Simulation, Datenblattwerte der Wägezelle |
| `measurement_diagnosis` | Rauschen live (letzte Sekunden bei voller Datenrate), letzte Rauschanalyse (`n`) und letzter Rauschvergleich (`nv`), **Nullpunkt in Ruhe** zwischen den Pressungen (je 2 min ein Eintrag über bis zu 8 h: Mittel, Streuung, Ruhezeit; lineare Drift in N/h – Temperaturdrift und Kriechen nach Last), **Steifigkeit** (N/mm, Nachgiebigkeit µm/N) aus der gespeicherten [Steifigkeitsprüfung](#steifigkeitsprüfung-bis-20-kg) mit Linearität, Hysterese, Nullpunktrückkehr und – mit `history` – allen Messpunkten, sonst aus der Hub-Kalibrierung, wenn sie mindestens 0,05 mm und 20 N über den Kontakt fährt (sonst `determined: false` mit Grund), verlorene Messwerte. Argument `history` (Standard true) |
| `list_batches` | alle Lose (Sitzungen) mit Name, Notiz, Anzahl Pressungen |
| `batch_overview` | Kennwerte je Pressung eines Loses (Schlüssel wie im JSON-Export) und die Zusatzdaten der Hauptseite (Ladedaten, Hülse, MV, CBTO); Argumente `batch` (Standard: aktives Los), `from`, `max` (≤ 500, weiterblättern über `next_nr`), `extra` |
| `press_curve` | Kraft-Weg-Kurve einer Pressung, `[path_mm, force_N, t_ms]`, auf `max_points` gemittelt (Standard 400, ≤ 1984); Argumente `batch`, `nr` |

Während der Antrieb fährt, antworten `batch_overview` und `press_curve` mit einem Fehler (`isError`), die anderen
Werkzeuge gehen immer. **Kein Werkzeug ändert etwas:** Pressen, Fahren und Einstellen bleiben der Weboberfläche
vorbehalten.

Verbinden (falls `opensmartpress.local` nicht aufgelöst wird, die IP-Adresse aus dem seriellen Monitor nehmen):

```
claude mcp add --transport http opensmartpress http://opensmartpress.local/mcp
```

Programme mit JSON-Konfiguration nehmen `{"mcpServers": {"opensmartpress": {"type": "http", "url": "http://opensmartpress.local/mcp"}}}`;
Programme, die nur stdio können, gehen über eine Brücke wie `npx mcp-remote http://opensmartpress.local/mcp --allow-http`.
Cloud-Agenten (z. B. Konnektoren eines Web-Chats) erreichen den Pico im lokalen Netz nicht; der Agent muss auf einem
Rechner im selben Netz laufen. Den Pico nicht ins Internet stellen (kein Passwort, siehe Hinweise). Test ohne Agent:

```
curl -X POST -H "Content-Type: application/json" -d "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"tools/call\",\"params\":{\"name\":\"measurement_diagnosis\",\"arguments\":{\"history\":false}}}" http://opensmartpress.local/mcp
```

Schutz gegen DNS-Rebinding (eine fremde Webseite im Browser, die ihren Namen auf die IP des Pico umbiegt): Trägt eine
Anfrage die Kopfzeile `Origin` (Browser immer), muss sie eine IP-Adresse, `localhost` oder ein `.local`-Name sein,
sonst 403. Agenten außerhalb eines Browsers senden kein `Origin`.

## Beispielmessung: Rauschen nach Datenrate

Unbelastete Zelle in der Presse, Motor eingeschaltet (stehend), WLAN an, PGA 64, Faktor 11,62 Counts/g, je 3 s
(Rauschvergleich der Weboberfläche bzw. `nv`; früherer Testaufbau mit ADS1256-Modul und 7,68-MHz-Quarz, auf
der Steuerplatine noch nicht wiederholt):

| SPS | σ Einzelwert | σ nach Mittelung auf 10 SPS | effektive Auflösung |
|---:|---:|---:|---:|
| 100 | 33,0 Counts (2,84 g) | 0,75 g | 19,0 Bit |
| 500 | 48,8 Counts (4,20 g) | 0,58 g | 18,4 Bit |
| 1000 | 63,0 Counts (5,42 g) | 0,49 g | 18,0 Bit |
| 2000 | 78,2 Counts (6,73 g) | 0,52 g | 17,7 Bit |
| 3750 | 106,8 Counts (9,19 g) | 0,42 g | 17,3 Bit |
| 7500 | 143,5 Counts (12,35 g) | 0,47 g | 16,8 Bit |
| 15000 | 181,7 Counts (15,64 g) | 0,40 g | 16,5 Bit |
| 30000 | 210,3 Counts (18,10 g) | 0,62 g | 16,3 Bit |

Bei hoher Datenrate ist jeder einzelne Wert unruhiger, nach dem Mitteln sind 500–15000 SPS aber gleich genau
(0,4–0,5 g, Unterschiede innerhalb der Unsicherheit eines 3-s-Laufs). Gegenüber einer früheren Messung ohne Motor
(Faktor 10,06) ist das Rauschen ab 1000 SPS in Counts nur 3–6 % höher: der eingeschaltete Treiber stört kaum.
Die Werte hängen stark von Aufbau, Versorgung und Umgebung ab.

## Aufbau der Software

Die beiden Kerne (Cortex-M33) des RP2350 teilen sich die Arbeit:

| Kern | Aufgaben |
|---|---|
| Kern 1 | Alle Zugriffe auf den ADS1256: Initialisierung, Datenrate, Kalibrierung, DRDY-Interrupt. Jeder Messwert kommt mit laufender Nummer und Zeitstempel in einen Ringpuffer. Außerdem der Antrieb: Schritterzeugung per PWM, Rampen, Ablauf der Endpunkt-Kalibrierung, Kraftüberwachung im ADC-Interrupt, Taster und Alarmeingang. |
| Kern 0 | Verarbeitung (Glättung, Statistik, Überwachung, Tara/Kalibrierung), USB, WLAN und Webserver. Aufträge an den ADC gehen über ein Postfach an Kern 1. |

WLAN-Code darf im arduino-pico-Core ohne FreeRTOS nur auf Kern 0 laufen, daher diese Aufteilung.

Der Programmcode liegt in `src/`; die Arduino IDE übersetzt diesen Ordner automatisch mit. Bezeichner, Kommentare und
Dateinamen darin sind englisch (Begriffe: [docs/glossary.md](docs/glossary.md)).

```
OpenSmartPress/
├── OpenSmartPress.ino        setup/loop (Kern 0) und setup1/loop1 (Kern 1)
├── wifi_credentials.example.h Vorlage für wifi_credentials.h (optionale WLAN-Vorgabe für die Entwicklung)
├── LICENSE                    CC BY-NC-SA 4.0 (gesamtes Projekt)
├── src/
│   ├── config.h               Pins, Referenz, Nennlast, Grenzwerte
│   ├── adc.*                  ADS1256-Objekt, Postfach Kern 0 → Kern 1, Init, Datenrate
│   ├── processing.*           Messwerte abholen, Überlast-/Übersteuerungswarnung, DRDY-Timeout
│   ├── filter.*               Glättung (gleitender Mittelwert über eine Zeit)
│   ├── statistics.h           Welford-Statistik, Ergebnis einer Rauschmessung
│   ├── jobs.*                 Tara, Kalibrierung, Rauschanalyse, Rauschvergleich
│   ├── usb_output.*           Ausgabemodi lesbar/CSV/Plotter/binär, #CFG-Zeile
│   ├── commands.*             Befehle aus seriellem Monitor und Weboberfläche
│   ├── motor.*                Antrieb auf Kern 0: Parameter, Sicherheitsprüfungen, Meldungen
│   ├── settings.*             Einstellungen im Flash (/einst.bin, Rückfall EEPROM): Tara, Faktor, Antrieb;
│   │                          WLAN-Zugangsdaten (/wlan.bin)
│   ├── message.*              Meldungen an USB und Web-Protokoll
│   ├── archive.h              Los-Archiv (.wza): Aufbau, stückweiser Leser (Export/Import)
│   ├── json_reader.h          minimaler JSON-Leser für Anfragen (MCP)
│   ├── zero_point.h           Verlauf des Nullpunkts in Ruhe (Drift, MCP-Diagnose)
│   ├── checksum.*             CRC-32 (Flash) und CRC-8 (Binärrahmen)
│   ├── frame.h                USB-Binärrahmen (Modus 4)
│   ├── welford.h              Welford-Statistik (Mittelwert, Streuung)
│   ├── watchdog.*             Hardware-Watchdog für Kern 0, Herzschlag-Überwachung von Kern 1, Stapelbelegung
│   ├── press.*                Pressvorgang: Startprüfung, Kraft-Weg-Kurve, Kennwerte
│   ├── batches.*              Sitzungen und Pressungen im Flash (LittleFS)
│   ├── drivers/
│   │   ├── ADS1256.*          RDATAC-Dauerbetrieb, Interrupt (im RAM), Ringpuffer, Lückenerkennung
│   │   ├── Drive.*            HB808C: PWM-Schritte, Rampen, Endpunkt-Kalibrierung, Kraftüberwachung
│   │   ├── DieStopGuard.h     Anschlag der Matrize beim Setzen erkennen
│   │   ├── LoadFilter.h       Lastmittel für die Kraftüberwachung
│   │   └── SensorGuard.h      Sensorfehler: Messwert übersteuert oder eingefroren
│   └── web/
│       ├── wifi_manager.*     WLAN-Verbindung, mDNS, Einrichtungs-Hotspot, Befehl 'wifi'
│       ├── wifi_web.cpp       Routen der WLAN-Seite, Umleitung der Hotspot-Anfragen
│       ├── webserver.*        HTTP-Routen, JSON für /data
│       ├── press_web.cpp      Routen der Hauptseite (/, /press/…, /batch…), Sitzungen, Export
│       ├── mcp_web.cpp        MCP-Schnittstelle für KI-Agenten (POST /mcp, nur lesende Werkzeuge)
│       ├── live_data.*        Diagrammpunkte und Live-Statistik
│       └── pages/             device.h (Waage & Antrieb), press.h (Hauptseite: Setzen, Auswertung, Einstellungen), wifi.h (WLAN), style.h,
│                              language.h (DE/EN); gz/ = gzip-Fassungen, die die Firmware ausliefert
├── tools/motortest/          eigener Sketch nur für den Antrieb (Fehlersuche, OHNE Kraftüberwachung;
│                             Befehle über seriellen Monitor/Plotter, 'h' = Hilfe)
├── tools/check_language.py    prüft, ob jeder Text der Weboberfläche eine deutsche Übersetzung hat
├── tools/check_ram.py          prüft nach dem Übersetzen, dass die Interrupt-Routinen nichts im Flash aufrufen
├── tools/pack_pages.py        erzeugt src/web/pages/gz/ aus den Seiten (nach jeder Seitenänderung ausführen)
├── tools/check_mcp.py          prüft, ob die MCP-Werkzeugliste in mcp_web.cpp gültiges JSON ist
├── tools/build_companion.py   baut den Smartphone-Begleiter aus der Pressseite nach companion/dist/
├── tests/host/                Tests der hardwareunabhängigen Logik auf dem PC (sh tests/host/run.sh)
├── .github/workflows/         CI: Tests, Übersetzungen, Übersetzen ohne Warnungen, RAM-Grenze, Interrupt-Code im RAM
├── companion/                 Smartphone-Begleiter für den Schießstand (Web-App, GitHub Pages; Konzept und Dateiformat)
├── docs/                      Hardwaredaten (hardware.de.md / hardware.md), Bildschirmfotos
├── 3dprint/                   Pressenrahmen für den 3D-Druck (STL, STEP, FreeCAD), siehe 3dprint/README.de.md
└── pcb/                       Steuerplatine (KiCad 10, v1.0): steuerplatine/ wird von werkzeug/platine_erzeugen.py erzeugt
```

### Datenformate

**USB, Binärmodus (`m 4`):** 8 Byte je Messwert

| Byte | Inhalt |
|---|---|
| 0–1 | Synchronwort `A5 5A` |
| 2–3 | laufende Nummer, uint16 little-endian (Lücke = verlorene Werte) |
| 4–6 | Messwert in Counts, int24 little-endian, Zweierkomplement |
| 7 | CRC-8 (Polynom 0x07, Startwert 0x00) über Byte 2–6 |

Textmeldungen beginnen immer mit `#` und können zwischen den Rahmen stehen. Die Zeile `#CFG …` enthält alle
Umrechnungsgrößen (Datenrate, µV pro Count, Tara, Faktor) und wird nach jeder Änderung gesendet. Dazu kommen
`fw` (Firmware-Version: Release-Tag, `dev-<commit>` aus der GitHub-Action, `dev` bei lokalem Übersetzen) und
`fw_date` (Übersetzungsdatum, `JJJJ-MM-TT`):

```
Gramm = (Counts − tare) / factor
µV    = Counts × uv_count
```

**USB, CSV-Modus (`m 2`):** `seq,t_us,raw` mit Ganzzahlen.

**HTTP:**

| Adresse | Inhalt |
|---|---|
| `GET /` / `GET /device` | Hauptseite / Waage & Antrieb, gzip-komprimiert (`Content-Encoding: gzip`). Auch während der Antrieb fährt: der Pico sendet in Stücken von 2 KB und leert dazwischen die Puffer für Messwerte und Pressaufzeichnung. Die Hauptseite fragt vor dem Verlassen nach, solange der Antrieb fährt (die Rohdaten der laufenden Pressung im Browser wären sonst unvollständig). |
| `GET /setup` | Einrichtungs-Assistent (gzip) |
| `GET /style.css` / `GET /language.js` | gemeinsames Stylesheet / Sprachwahl mit den deutschen Texten aller Seiten (gzip, 5 min zwischengespeichert) |
| `GET /data?p=<punkt>&l=<log>` | JSON: Konfiguration (`cfg.setup` = Einrichtungs-Bits: 1 Antrieb geprüft, 2 abgeschlossen), Diagrammpunkte (Zeit, Mittel, Min, Max, geglättet), Statistik, Antrieb, neue Protokollzeilen |
| `POST /cmd` mit `c=<befehl>` | führt einen Befehl aus (Kopfzeile `X-OpenSmartPress: 1` nötig, siehe unten) |
| `GET /press/status` | JSON: Firmware-Version (`fw`, Übersetzungsdatum `fwd`), Bereitschaft, Antrieb, Einrichtungs-Bits (`setup`), aktive Sitzung, Live-Kurve, Rohdatenstand, neue Protokollzeilen |
| `GET /press/raw?id=&from=` | binär: jede Probe der laufenden/letzten Pressung ab Probe `from` (Kopf 48 Byte + 8 Byte je Probe, Format in `src/web/press_web.cpp` und `src/press.h`) |
| `GET /batches` | JSON: alle Sitzungen (`id`, `name`, `n`, `created` als Text, `et` Erstellzeit als Unix-Zeit, `note`) und Speicherbelegung |
| `GET /batch/index?id=` / `GET /batch/press?id=&nr=` | binär: Köpfe aller Pressungen / eine Pressung (Format in `src/batches.h`) |
| `GET /batch/export?id=&f=csv\|json` | Export zum Herunterladen (JSON enthält unter `batch.extra` die Zusatzdaten) |
| `GET /batch/archive?id=` | Los-Archiv `batch_NNNN.wza`: alle Dateien des Los-Ordners unverändert (Aufbau siehe unten); 409, solange der Antrieb fährt |
| `POST /batch/import` | Rumpf = Los-Archiv (`application/octet-stream`), Kopfzeile `X-OpenSmartPress: 1` → `{"ok":1,"id":<Nr>}` bzw. 422 (Grund im Protokoll). Die alte Nummer wird übernommen, wenn sie frei ist, sonst die nächste freie; das aktive Los bleibt |
| `GET /batch/extra?id=` / `POST /batch/extra?id=` | Zusatzdaten der Hauptseite (`/s/<id>/zusatz.json`: Ladedaten, Sortierung, nächste Hülsennummer, je Pressung Hülse/v0/CBTO/Flieger/Bemerkung, Schießstanddaten `stand` des Begleiters) lesen (`{}` ohne Datei) bzw. ersetzen: Rumpf = JSON-Objekt als `text/plain`, höchstens 16 KB, Kopfzeile `X-OpenSmartPress: 1`; 409, solange der Antrieb fährt |
| `POST /batch` mit `a=new\|select\|close\|edit\|delete\|delete_press` | Sitzungen verwalten, `delete_press` mit `id` und `nr` löscht eine Pressung (Kopfzeile `X-OpenSmartPress: 1`) |
| `GET /stiffness` / `POST /stiffness` | letzte Steifigkeitsprüfung (`/steif.json`, Aufbau siehe [Steifigkeitsprüfung](#steifigkeitsprüfung-bis-20-kg)) lesen (`{}` ohne Datei) bzw. ersetzen: Rumpf = JSON-Objekt als `text/plain`, höchstens 12 KB, Kopfzeile `X-OpenSmartPress: 1`; 409, solange der Antrieb fährt |
| `POST /time` mit `t=<unix>&tz=<min>` | Uhrzeit vom Browser (Kopfzeile `X-OpenSmartPress: 1`) |
| `POST /mcp` | MCP-Schnittstelle für KI-Agenten: JSON-RPC 2.0, nur lesende Werkzeuge, siehe [KI-Agenten (MCP)](#ki-agenten-mcp). Ohne Kopfzeile `X-OpenSmartPress` (ändert nichts); `Origin` nur IP, `localhost` oder `.local` |
| `GET /wifi` | WLAN-Seite; über den Einrichtungs-Hotspot die einzige Seite (alles andere: Umleitung 302 dorthin) |
| `GET /wifi/status` | JSON: Hotspot (`hotspot`, `hs_ssid`, `hs_ip`, `closes_in` = s bis zum Schließen), Verbindung (`connected`, `ssid`, `ip`, `name`, `rssi`), `error` (1 Netz nicht gefunden, 2 Passwort falsch, 3 fehlgeschlagen). Das Passwort wird nie gesendet. |
| `GET /wifi/networks` | JSON: Ergebnis der Netzsuche, `[ssid, rssi, offen]` je Netz (`{"scanning":1}`, solange sie läuft) |
| `POST /wifi` mit `a=scan\|save\|hotspot_on\|hotspot_off\|forget` | Netzsuche starten, Zugangsdaten speichern (`ssid`, `pw` – fehlt es, bleibt das bisherige –, `name`), Hotspot öffnen/schließen, Zugangsdaten löschen (Kopfzeile `X-OpenSmartPress: 1`) |

Schreibende Anfragen (`POST /cmd`, `/batch`, `/batch/extra`, `/batch/import`, `/stiffness`, `/time`, `/wifi`) müssen die Kopfzeile `X-OpenSmartPress: 1` mitschicken, sonst
antwortet der Pico mit 403. Ein Browser setzt eine solche Kopfzeile für eine fremde Webseite nur nach einer
CORS-Vorabfrage, die der Pico nie erlaubt. So kann keine andere Webseite (Link, Bild, Formular) einen Befehl oder
eine Fahrt auslösen. Von der Kommandozeile:

```
curl -X POST -H "X-OpenSmartPress: 1" --data "c=i" http://opensmartpress.local/cmd
```

**Los-Archiv (`.wza`, `src/archive.h`):** alle Dateien von `/s/<id>/` unverändert (little-endian). Kopf 16 Byte:
`"WZA1"` | Version u16 (1) | Anzahl Dateien u16 | Summe der Dateigrößen u32 | Nummer des Loses u16 | 0 u16. Dann je
Datei: Name (16 Byte, mit `\0` aufgefüllt, `[a-z0-9._]`) | Größe u32 | Inhalt | CRC-32 des Inhalts. `meta.bin` steht
zuerst. Der Import schreibt in einen neuen Ordner mit der Marke `import.lauf` und legt `meta.bin` (mit der neuen
Nummer) erst zuletzt an; eine nach Stromausfall stehengebliebene Marke räumt der nächste Start weg. Sichern und
Einspielen von der Kommandozeile:

```
curl -o batch_0007.wza "http://opensmartpress.local/batch/archive?id=7"
curl -X POST -H "X-OpenSmartPress: 1" -H "Content-Type: application/octet-stream" --data-binary @batch_0007.wza http://opensmartpress.local/batch/import
```

## Hinweise

- Die Weboberfläche hat **keinen Passwortschutz**. Jeder im selben WLAN kann tarieren, kalibrieren, die
  Datenrate ändern und den Antrieb fahren. Die Kopfzeile `X-OpenSmartPress` schützt nur vor fremden Webseiten im
  Browser, nicht vor Programmen im Netz. Die Presse daher nur in einem eigenen, vertrauenswürdigen WLAN betreiben.
  Die MCP-Schnittstelle (`/mcp`) liest nur, gibt aber jedem Gerät im Netz alle Messdaten.
- Beim Speichern (`s`) und bei Ratenwechseln gehen kurz Messwerte verloren; sie werden gezählt.
- `wifi off` lässt sich nur über USB rückgängig machen.
- Der **Einrichtungs-Hotspot ist offen** (ohne Passwort) und nur zur Einrichtung gedacht; darüber ist nur die
  WLAN-Seite erreichbar. Wer in Funkreichweite ist, während er offen ist, kann die Zugangsdaten ändern. Das
  WLAN-Passwort steht im Klartext im Flash des Pico.
- **Watchdog:** Hängt Kern 0 länger als 8 s, startet der Pico neu. Kern 1 meldet sich ständig mit einem
  Herzschlag; bleibt er länger als 1 s aus, sperrt Kern 0 sofort die Schrittimpulse und startet neu. Nach so einem
  Neustart steht eine Warnung im Protokoll, `wd` zeigt den Grund. Ungespeicherte Tara/Kalibrierung geht dabei verloren.
  `wd` zeigt außerdem, wie viel Stapel jeder Kern seit dem Start höchstens belegt hat.
- **Einstellungen speichern (`s`):** Die Firmware schreibt `/einst.neu`, liest sie zurück und benennt sie auf
  `/einst.bin` um. Ein Stromausfall dabei hinterlässt immer die alte oder die neue Fassung. Ältere Firmware
  speicherte im EEPROM-Bereich; diese Werte werden beim ersten Start übernommen und mit `s` in die Datei geschrieben.
- **Tests:** `sh tests/host/run.sh` (braucht g++, unter Windows z. B. in WSL) prüft CRC, Binärrahmen, Statistik,
  die Sensorfehler-Erkennung, das Los-Archiv, den JSON-Leser der MCP-Schnittstelle und den Nullpunktverlauf auf dem PC. `python tools/check_language.py` prüft, ob jeder Text der Weboberfläche
  eine deutsche Übersetzung hat. Die GitHub-Action `.github/workflows/firmware.yml` führt diese Prüfungen aus und
  übersetzt die Firmware; sie schlägt bei Compiler-Warnungen, mehr als 410 000 Byte statischem RAM, veralteten
  gzip-Seiten (`python tools/pack_pages.py --check`) oder einem Aufruf in den Flash aus Interrupt-Code fehl (`python tools/check_ram.py <build-ordner>` nach
  `arduino-cli compile --build-path <build-ordner>`).
- **Releases:** Ein Tag `v<version>` auf `main` (`git tag v1.0.0`, `git push origin v1.0.0`) lässt die Action die
  Firmware mit dieser Version übersetzen (`fw_version.h`, siehe `src/version.h`), alle Prüfungen ausführen und ein
  GitHub-Release mit `opensmartpress-<version>-pico2w.uf2` und dessen SHA-256 anlegen. Ein Tag mit Bindestrich
  (`v1.0.0-rc1`) wird zur Vorabversion. Jeder andere Lauf behält die `.uf2` als Artefakt.

## Lizenz

Das gesamte Projekt (Firmware, Werkzeuge, Tests, Steuerplatine `pcb/`, 3D-Druckteile `3dprint/` und Dokumentation)
steht unter der Lizenz [Creative Commons Namensnennung – Nicht kommerziell – Weitergabe unter gleichen Bedingungen 4.0 International](https://creativecommons.org/licenses/by-nc-sa/4.0/deed.de)
(`CC-BY-NC-SA-4.0`), siehe [LICENSE](LICENSE):

- **Namensnennung:** Urheber nennen, Lizenz verlinken und Änderungen kenntlich machen.
- **Nicht kommerziell:** keine kommerzielle Nutzung – insbesondere kein Verkauf der Firmware, Platinen, Geräte,
  Bausätze oder Teile aus diesem Projekt. Für eine kommerzielle Lizenz bitte den Autor kontaktieren.
- **Weitergabe unter gleichen Bedingungen:** veränderte Fassungen müssen unter derselben Lizenz veröffentlicht werden.

Vor dieser Änderung veröffentlichte Stände (bis `v0.9.0-rc1` und `steuerplatine-v1.0`) bleiben unter ihren
bisherigen Lizenzen (GPL-3.0-or-later / CERN-OHL-S-2.0) verfügbar.

Copyright © 2026 EggCe
