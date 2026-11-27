# OpenSmartPress

[English](README.en.md) · **Deutsch**

Präzise Kraft- und Gewichtsmessung mit einer 50-kg-Wägezelle, einem 24-Bit-ADC **ADS1256** und einem
**Raspberry Pi Pico 2 W**. Die Messwerte erscheinen live im Browser über WLAN und über USB auf dem PC.
Datenraten von 2,5 bis 30 000 Messungen pro Sekunde lassen sich im Betrieb umschalten.

> Die Firmware läuft nur auf dem **Raspberry Pi Pico 2 W (RP2350)**.

> Status: Testaufbau. Firmware und Weboberfläche laufen, Einstellungen und Grenzwerte sind auf den
> unten beschriebenen Aufbau zugeschnitten.

**Video:** OpenSmartPress im Einsatz (Klick auf das Bild öffnet YouTube)

[![OpenSmartPress auf YouTube](https://img.youtube.com/vi/wHO0QPex5B8/hqdefault.jpg)](https://www.youtube.com/watch?v=wHO0QPex5B8)

## Funktionen

- **Dauerbetrieb des ADS1256** (RDATAC) mit DRDY-Interrupt auf einem eigenen Prozessorkern, SPI mit 1,9 MHz,
  Ringpuffer für 4096 Messwerte. Verlorene Werte werden gezählt und angezeigt.
- **Weboberfläche** direkt vom Pico: Gewichtsanzeige, Live-Diagramm Zeit/Gewicht mit Min/Max-Band,
  Live-Statistik, Protokoll und Befehlszeile, auf **Deutsch oder Englisch** (Umschalter DE/EN). Erklärungen und
  Einstelltipps stehen in [help.md](help.md) (englisch: [help.en.md](help.en.md)).
- **Glättung** als gleitender Mittelwert über eine frei wählbare Zeit (0–60 s), unabhängig von der Datenrate.
- **Tara und Kalibrierung** mit Plausibilitätsprüfung (Empfindlichkeit in mV/V, Unsicherheit des Faktors).
- **Rauschanalyse**: Standardabweichung in Counts, µV und Gramm, effektive und rauschfreie Auflösung,
  Streuung nach Mittelung auf 10 SPS. Mit `nv` werden mehrere Datenraten automatisch verglichen.
- **Überwachung**: Warnung ab 100 % Nennlast, Alarm ab 120 % (LED), Erkennung eines übersteuerten ADC.
  Ein Sensorfehler (Messwert am Anschlag oder eingefroren) stoppt und sperrt jede Abwärtsfahrt.
- **PC-Programm** `tools/waegezelle_plot.py` für die Aufzeichnung jedes einzelnen Messwerts über USB.
- Einstellungen (Tara, Faktor, Glättung, Datenrate, Antrieb) bleiben im Flash gespeichert, stromausfallsicher
  in der Datei `/einst.bin` (LittleFS).

## Hardware

| Teil | Typ / Wert |
|---|---|
| Mikrocontroller | Raspberry Pi Pico 2 W bzw. 2 WH (RP2350, ARM-Kerne, 4 MB Flash) |
| ADC | ADS1256-Modul, 7,68-MHz-Quarz, Referenz ADR03 (2,5 V), 5 V Versorgung, 3,3-V-Logik |
| Wägezelle | 50 kg, Flachmembran, 350-Ω-Vollbrücke, 1,0–2,0 mV/V |
| Brückenspeisung | 5,00 V aus einem LT3042 (rauscharmer Linearregler) |

Datenblattwerte der Teile und was sie für diesen Aufbau bedeuten: [docs/hardware.md](docs/hardware.md).

### Verdrahtung

Plan als Grafik: [docs/Verdrahtung_PicoWH_ADS1256.svg](docs/Verdrahtung_PicoWH_ADS1256.svg)

| Pico | ADS1256 | Funktion |
|---|---|---|
| GP18 | SCLK | SPI0 Takt |
| GP19 | DIN | SPI0 TX |
| GP16 | DOUT | SPI0 RX |
| GP17 | CS | Chip Select (als GPIO) |
| GP20 | DRDY | Daten bereit |
| GP21 | PDWN | Power-Down (optional) |
| VBUS / GND | 5V / GND | Versorgung |

| Wägezelle | Anschluss |
|---|---|
| Rot | +5,00 V (LT3042) |
| Schwarz | GND |
| Grün | AIN0 |
| Weiß | AIN1 |

Messung differenziell AIN0–AIN1, Eingangspuffer an, PGA 64: Messbereich ±78,125 mV, 1 Count = 9,313 nV.

### Antrieb

Nema-23-Closed-Loop-Schrittmotor mit Treiber **HB808C** (PUL/DIR, 24–80 V, Signaleingänge 4,5–28 V), Hub 45 mm,
„ab“ = Rechtslauf.

| Pico | Anschluss | Hinweis |
|---|---|---|
| GP2 | PUL | über 5-V-Pegelwandler (z. B. 74AHCT125) oder Transistor, 3,3 V reichen nicht |
| GP3 | DIR | wie PUL |
| GP4 | ENA | empfohlen (`mp ena`), über den Not-Aus-Kreis führen |
| GP5 | ALM | optional, Alarmausgang des Treibers (`mp alm`) |
| GP6 | START-Taster gegen GND | startet eine Pressung (wenn alles bereit ist) |
| GP7 | STOPP-Taster gegen GND | hält sofort an (Software, kein Not-Aus) |
| GP10 / GP11 | Encoder EA+ / EB+ (nur Prüfbefehl `enc`) | je über Spannungsteiler 10 kΩ / 20 kΩ nach GND (5 V → 3,3 V), GND an EGND; nach dem Test wieder abklemmen |

Ein Nema 23 an einer Spindel kann ein Vielfaches der 50 kg Nennlast drücken. Die Kraftgrenze im Pico ist schnell,
ersetzt aber keinen **Not-Aus** und keinen mechanischen Anschlag.

**Not-Aus (Pflicht für den Betrieb):** Der STOPP-Taster an GP7 wird von der Firmware abgefragt. Hängt die Firmware
oder ist Kern 1 gerade mit dem ADC beschäftigt (Selbstkalibrierung, bis ca. 3 s), wirkt er nicht. Ein Not-Aus muss
deshalb **fest verdrahtet** und unabhängig vom Pico sein (EN ISO 13850, Auslegung nach EN ISO 13849-1):

- Not-Aus-Taster (rastend, Öffner, zwangsöffnend) in Reihe mit der Spule eines Sicherheitsrelais bzw. Schützes.
- Das Schütz trennt die Versorgung des HB808C (24–80 V). Zusätzlich ENA über einen zweiten Öffnerkontakt führen,
  damit der Treiber auch bei klebendem Schütz gesperrt ist; in der Firmware dann `mp ena 1` bzw. `2`.
- Nach dem Entriegeln darf der Motor nicht von selbst anlaufen: Das Schütz zieht erst über einen separaten
  Freigabe-Taster wieder an (Selbsthaltung). Danach Hub neu kalibrieren, die Position ist unbekannt.
- Ohne ENA erinnert die Firmware bei der ersten Fahrt nach dem Einschalten daran.

**Für wenig Rauschen:** ADS1256-Modul ebenfalls aus dem LT3042 versorgen, Sternmasse am AGND des ADS1256,
Signalleitungen Grün/Weiß verdrillen und vom Pico fernhalten. Den Einfluss des WLAN-Funks kannst du mit
`wlan aus` / `wlan an` und einem Rauschvergleich messen.

## Software einrichten

1. **Arduino IDE** installieren und den Core **„Raspberry Pi Pico/RP2040/RP2350“ von Earle Philhower**
   über den Boardverwalter hinzufügen (entwickelt mit Version 6.3.2). Weitere Bibliotheken sind nicht nötig.
2. Repository klonen. Der Ordner muss `Waegezelle_Test` heißen, damit die Arduino IDE
   den Sketch öffnet.
   ```
   git clone https://github.com/EggCe/OpenSmartPress.git Waegezelle_Test
   ```
3. *Optional (Entwicklung):* `wlan_zugang.beispiel.h` nach **`wlan_zugang.h`** kopieren und SSID und Passwort
   eintragen (nur 2,4-GHz-Netze). Diese Datei wird nicht ins Repository übernommen; sie gilt nur, solange keine
   Zugangsdaten über die Seite `/wlan` gespeichert sind. Ohne sie startet die Waage im Einrichtungs-Hotspot
   (siehe [WLAN einrichten](#wlan-einrichten)).
4. `Waegezelle_Test.ino` öffnen, Board **„Raspberry Pi Pico 2W“**, unter *Werkzeuge → CPU Architecture*
   **„ARM“** und unter *Werkzeuge → Flash Size* **„4MB (Sketch: 2MB, FS: 2MB)“** wählen, dann hochladen
   (ein anderes Board oder RISC-V bricht das Übersetzen mit einer Meldung ab). Im Dateisystem liegen die
   Sitzungen. Mit arduino-cli:
   ```
   arduino-cli compile --upload -p COM5 --fqbn rp2040:rp2040:rpipico2w:arch=arm,flash=4194304_2097152 .
   ```
5. Seriellen Monitor öffnen (Zeilenende „Neue Zeile“). Nach dem Start erscheint die Adresse der Weboberfläche:
   ```
   # WLAN verbunden: http://192.168.x.x  bzw. http://waegezelle.local
   ```
   Ohne Zugangsdaten erscheint stattdessen der Name des Einrichtungs-Hotspots.

## Bedienung

### Weboberfläche

| Adresse | Inhalt |
|---|---|
| `http://waegezelle.local/` | **Hauptseite** mit drei Ansichten: **Setzen** (Setzkurve, Ergebnis der letzten Patrone, Bereitschaft, START/STOPP, Patronen), **Auswertung** (Sortierung, Verteilung, v0, Serien, Trend, Statistik, Ladedaten, Lose vergleichen und verwalten), **Einstellungen** (Setzablauf, Auswertung, Darstellung, Simulation, Protokoll). `/presse` zeigt dieselbe Seite. |
| `http://waegezelle.local/geraet` | **Waage & Antrieb** (Service, über Einstellungen): Live-Waage mit Verlauf, Datenrate, Glättung, Rauschtests, Tippbetrieb, Hub kalibrieren, Steifigkeitsprüfung, Protokoll und der **Einrichtungs-Assistent** (`/geraet#assistent`) |
| `http://waegezelle.local/wlan` | WLAN einrichten: Netz suchen, Zugangsdaten, Gerätename, Hotspot (Einstellungen › WLAN) |

Funktioniert `waegezelle.local` nicht, die IP-Adresse aus dem seriellen Monitor verwenden. Die Seiten liegen
im Flash des Pico und brauchen kein Internet. Der Knopf „Hilfe“ öffnet [help.md](help.md) (englisch
[help.en.md](help.en.md)) auf GitHub (dafür ist Internet nötig): alle Regler und Kennzahlen erklärt, Einstelltipps,
Kalibrierablauf.

Die Oberfläche spricht die Sprache des Wiederladens: eine Pressung heißt **Patrone**, eine Sitzung **Los**, das
Werkzeug **Matrize**, die mittlere Plateaukraft **Halsdruck**, die Einführspitze **Losbrechkraft**; Hersteller-Lose von
Geschoss und Hülse heißen **Charge**. Befehle, Protokoll und Dateiformate behalten die technischen Namen
(`sit`, `pr`, Sitzung, Pressung).

**Sprache und Farbschema:** Oben rechts schalten **DE / EN** die Sprache und Sonne/Mond zwischen **hell** und
**dunkel** um; unter Einstellungen › Darstellung gibt es zusätzlich „System“ (folgt Laptop/Tablet, Standard). Beides
wird im Browser gespeichert und gilt für alle Seiten; ohne Sprachwahl entscheidet die Browsersprache. Umgeschaltet
wird sofort ohne Neuladen, also auch während der Antrieb fährt. Zahlen- und Datumsformat folgen der Sprache, ebenso
die CSV-Exporte des Browsers (Deutsch: `;` und Dezimalkomma, Englisch: `,` und Dezimalpunkt). Protokoll,
Rückmeldungen des Pico und der Los-Export des Pico (`/sitzung/export`) bleiben deutsch.

Gedacht für Laptop oder Tablet am Ladetisch (ab etwa 1180 px Breite passt die Ansicht Setzen ohne Scrollen auf einen
Bildschirm, auf Touch-Geräten sind alle Bedienflächen mindestens 48 px hoch); auf dem Handy stapeln sich die Karten.
Kein Zugriffsschutz. Solange der Antrieb fährt, steht unten eine STOPP-Leiste; Antworten und Fehler des Pico
erscheinen kurz unten rechts; ohne Verbindung sperrt ein roter Balken die Befehlsknöpfe (außer STOPP).

**Setzen – Setzkurve, Ergebnis, Bereitschaft und START** (Beispieldaten, ausgerichtet ab Kontakt, mit
Halsdruck-Fenster, Plateau-Gerade und einer Patrone mit zu niedrigem Halsdruck):

![Setzen: Setzkurve, Ergebnis und START](docs/press-view.png)

**Einstellungen – Setzablauf, Auswertung, Darstellung und Simulation** (heller Modus):

![Einstellungen im hellen Modus](docs/stats-view.png)

**Auswertung – Sortierung, Verteilung, „Lohnt das Sortieren?“ (Halsdruck ↔ v0), Serien, Trend und Statistik:**

![Auswertung](docs/trend-view.png)

**Waage & Antrieb – Live-Waage, Verlauf, Antrieb und Einrichtungs-Assistent:**

![Waage & Antrieb](docs/weight-view.png)

**Empfohlene Grundeinstellung zum Wiegen:** 2000 SPS, Glättung 0,5 s, Statistik 2–5 s.

### WLAN einrichten

Die Zugangsdaten werden ohne neue Firmware eingestellt und liegen in `/wlan.bin` im Flash (bleiben bei
Firmware-Updates erhalten).

1. Hat die Waage keine Zugangsdaten, öffnet sie beim Einschalten das **offene WLAN `Waegezelle-XXXX`**
   (XXXX = Ende der MAC-Adresse). Dasselbe passiert, wenn das eingestellte Netz seit dem Einschalten 2 Minuten
   lang nicht erreichbar war, wenn beim Einschalten **START und STOPP gleichzeitig gedrückt** sind, oder mit
   `wlan hotspot` bzw. dem Knopf „Hotspot öffnen“ auf der Seite `/wlan`.
2. Handy oder Laptop mit `Waegezelle-XXXX` verbinden. Die Einrichtungsseite öffnet sich von selbst
   (Anmeldeseite); sonst `http://192.168.42.1/wlan` aufrufen (die Adresse steht auch im seriellen Monitor).
3. **Netze suchen**, Netz antippen, Passwort eingeben, optional einen Gerätenamen (z. B. `presse-2`, dann
   `http://presse-2.local`; nötig, wenn mehrere Waagen im selben Netz sind), **Speichern und verbinden**.
4. Steht die Verbindung, zeigt die Seite die neue Adresse und der Hotspot schließt nach 60 s. Danach das Handy
   wieder mit dem eigenen WLAN verbinden. Klappt es nicht (Passwort falsch, Netz nicht gefunden), bleibt der
   Hotspot offen und die Seite zeigt den Grund. Von Hand geöffnet (Tasten, `wlan hotspot`, Knopf) bleibt er
   offen, bis neue Zugangsdaten gespeichert sind oder er geschlossen wird; bei bestehender Verbindung schließt
   er spätestens nach 10 min ohne Gerät im Hotspot.

Über den Hotspot ist **nur die WLAN-Seite** erreichbar, die übrigen Seiten nicht (jede andere Adresse wird auf
`/wlan` umgeleitet). Der Hotspot ist offen, also ohne Passwort: Solange er offen ist, kann jeder in Funkreichweite
die Zugangsdaten ändern. Er läuft deshalb nur zur Einrichtung. Ändern lässt sich das Netz auch später im
eingestellten Netz über `/wlan`; ist das neue Netz 2 Minuten lang nicht erreichbar, öffnet sich wieder der
Hotspot. Über USB geht es ohne Hotspot: `wlan netz <SSID>`, `wlan pw <Passwort>`, `wlan ok`.

Ein Verbindungsversuch hält Kern 0 bis zu einige Sekunden an. Er läuft daher nie, während der Antrieb fährt, und
bei offenem Hotspot nur, solange kein Gerät mit dem Hotspot verbunden ist.

### Erste Schritte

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
| `r <sps>` | Datenrate: 2.5 5 10 15 25 30 50 60 100 500 1000 2000 3750 7500 15000 30000 |
| `fl <s>` | Glättung in Sekunden (0 = aus) |
| `ws <s>` | Dauer der Live-Statistik im Web |
| `n [n]` | Rauschanalyse |
| `nv [s] [sps …]` | Rauschvergleich mehrerer Datenraten |
| `m <0..4>` | USB-Ausgabe: 0 aus, 1 lesbar, 2 CSV, 3 Arduino-Plotter, 4 binär |
| `wlan [an\|aus]` | WLAN-Status bzw. ein-/ausschalten |
| `wlan netz <SSID>` / `wlan pw <Passwort>` / `wlan name <name>` / `wlan ok` | WLAN-Zugangsdaten vorbereiten (Groß-/Kleinschreibung zählt, Leerzeichen erlaubt; `wlan pw` ohne Wert = offenes Netz) und mit `wlan ok` speichern und verbinden |
| `wlan hotspot [aus]` | Einrichtungs-Hotspot öffnen bzw. schließen |
| `wlan vergessen ja` | WLAN-Zugangsdaten löschen, Hotspot öffnen |
| `wd` / `wd test 0\|1` | Watchdog-Status / Kern 0 bzw. 1 zum Test aufhängen (löst Neustart aus) |
| `enc` / `enc 0` / `enc aus` | Encoder-Test: Quadratur an GP10/GP11 mitzählen (1 Umdrehung = 4 × Strichzahl) / Zähler null / beenden |
| `i` / `d` / `c` | Status / Register des ADS1256 / Selbstkalibrierung des ADC |
| `s` | Einstellungen im Flash speichern |
| `x` | Laufenden Auftrag abbrechen |
| `init` | ADS1256 neu initialisieren |
| `w ja` | Werkseinstellungen (löscht Tara und Kalibrierung) |

### Antrieb einrichten und Endpunkt kalibrieren

1. `mp spmm <Schritte pro mm>` setzen (Mikroschritte pro Umdrehung × Übersetzung / Spindelsteigung, z. B. 320).
   Vorher bewegt sich der Motor nicht.
2. Waage kalibriert, Datenrate 2000 SPS. Unter 500 SPS oder ohne kalibrierten Faktor fährt der Antrieb nicht.
3. Richtung prüfen: `mot ab 1` muss nach unten fahren, sonst `mp dir 0`/`1`. Weg mit `mot ab 10` nachmessen.
4. Erste Fahrten mit kleiner Kraftgrenze: `mp fmax 2000`. Mit `s` speichern.
5. **Endpunkt-Kalibrierung** (Hub kalibrieren) mit dem Webknopf oder `mot kal`, Werkzeug liegt auf der Zelle:
   - langsam abwärts, bis die Last um mehr als 100 g steigt: **Werkzeug-Endpunkt** = neuer Nullpunkt,
   - weiter bis Kontakt + 10 Schritte oder bis 50 kg (was zuerst kommt): **tatsächlicher Endpunkt**,
   - zurück zur Startposition bzw. mit `mp kalrueck <mm>` auf so viele mm über den Werkzeug-Endpunkt
     (0 = Startposition, höchstens der nutzbare Hub `mp hub`, auch über der Startposition); Kontakttiefe, Endpunkt, Kraft und Steifigkeit stehen im Protokoll.

Während jeder Abwärtsfahrt prüft Kern 1 jeden Messwert im ADC-Interrupt und stoppt innerhalb eines Schritts.
Stopp jederzeit mit `x`, der Esc-Taste im Browser, dem STOPP-Knopf oder dem STOPP-Taster.

| Befehl | Funktion |
|---|---|
| `mot` | Status, Position, letzte Kalibrierung |
| `mot kal` | Endpunkt-Kalibrierung (Hub kalibrieren) |
| `mot ab <mm>` / `mot auf <mm>` / `mot s <n>` | Tippbetrieb |
| `mot null` / `mot ein` / `mot aus` | Position 0 setzen, Motorstrom ein/aus |
| `mp` / `mp <name> <wert>` | Parameter anzeigen/setzen: `spmm dir inv ena alm vsuch vfahrt acc hub ueber kontakt fmax kalrueck anfahrt vpress vanfahrt vrueck halt` |

### Pressen (Produktion)

Auf der Hauptseite `http://waegezelle.local/` (Ansicht Setzen):

Die Bereitschaft steht rechts als Checkliste; ist etwas offen, ist START gesperrt und der Grund steht darunter.
Tara, Prüfgewicht und Hub zusammen führt der Einrichtungs-Assistent durch (Einstellungen › Assistent starten).

1. **Matrize einsetzen und tarieren** – das Gewicht der Matrize wird abgezogen.
2. **Hub kalibrieren** (ohne Patrone, nach jedem Einschalten nötig): Matrizen-Endpunkt = Weg 0, dazu der
   tatsächliche Endpunkt (Kontakt + `ueber` Schritte bzw. `fmax`).
3. **Los wählen oder anlegen** (Knopf „Los“ oben in der Kopfleiste; intern eine Sitzung).
4. **Patrone einsetzen, START** (Knopf auf der Seite, START-Taster oder `pr`): mit `vanfahrt` (Standard 3 mm/s) bis `anfahrt` mm (Standard 5,
   höchstens 45 mm, so knapp über dem Werkstück wie möglich) über dem
   Werkzeug-Endpunkt, mit `vpress` bis zum **kalibrierten Endpunkt** (früher bei `fmax`), `halt` ms halten, mit `vrueck` (Standard 3 mm/s) zurück.

Jede Pressung wird als Kurve **Kraft über Weg** gezeichnet und sofort im Flash gespeichert (ca. 200 Pressungen).
Alle Pressungen einer Sitzung liegen übereinander; ein Klick auf eine Kurve oder Tabellenzeile zeigt Spitzenkraft,
Endkraft, Kontakt, Presstiefe, mittlere Kraft, Standardabweichung, Spannweite, Pressarbeit und Zeiten, jeweils mit
Abweichung zum Mittel der Sitzung. Die Sitzungsstatistik fasst Mittel, σ und Spannweite aller Kennwerte zusammen.
Sitzungen lassen sich anlegen, öffnen, umbenennen, löschen und als **CSV** (Excel: Semikolon, Dezimalkomma) oder
**JSON** exportieren. Abgebrochene Pressungen werden markiert gespeichert und zählen nicht zur Statistik.
Wird der Speicher knapp, sichert **Archiv** ein Los verlustfrei als `.wza`-Datei auf dem PC; danach kann es gelöscht
und später mit **Los-Archiv importieren …** (auch auf einem anderen Pico) wieder eingespielt werden.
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
[help.md](help.md#wiederladen-geschosse-setzen).
In der Simulation haben die Kurven eine Einführspitze, und etwa jede zwölfte Pressung bekommt einen Riss.

Die **Krafteinheit** ist über dem Diagramm und unter Einstellungen › Darstellung wählbar (**N, kg, lbs**) und gilt für Diagramm, Kennwerte, Statistik und
den CSV-Export; der Browser merkt sich die Wahl. Gespeichert wird immer in N, der JSON-Export bleibt in N.
Mit **Achsen …** lassen sich Bereich (Auto oder fest von/bis) und Raster (Abstand der Gitterlinien) für Weg und
Kraft getrennt einstellen.

**Auflösung der Kurve:** Der Pico speichert höchstens 1984 Wegabschnitte über den Pressweg (Kraft je Abschnitt
gemittelt). Ist die Hauptseite während der Pressung offen, holt der Browser zusätzlich **jeden einzelnen Messwert**
(`GET /presse/roh`, alle 100 ms; Puffer im Pico 16384 Werte ≈ 8 s bei 2000 SPS) und speichert ihn in seiner
IndexedDB. Daraus entsteht eine Kurve mit einem Punkt je Motorschritt (z. B. 3,1 µm bei 320 Schritten/mm), die für
die ausgewählte Kurve, die Auswertung und den Download „Rohdaten CSV“ (Zeit, Weg, Kraft, Phase inkl. Haltezeit)
benutzt wird. Pressungen mit Rohdaten sind in der Tabelle mit **R** markiert. Ohne Rohdaten (Seite war zu,
WLAN-Lücke länger als der Puffer, anderer Browser) gilt die Pico-Kurve. Details in [help.md](help.md#auflösung-der-kurve).

**Simulation ohne Motor:** `sim an` (oder Schalter unter Einstellungen › Simulation). Die Schrittimpulse laufen ins Leere, die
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
| `pr` / `pr x` | Pressung starten / abbrechen |
| `sim an` / `sim aus` | Simulation ohne Motor (siehe unten) |
| `sim par` / `sim <name> <wert>` | Simulationsparameter: `werkzeug weg fmin fmax rauschen riss spitze` |
| `sit` | Sitzungen und Speicherbelegung anzeigen |
| `sit neu <Name>` / `sit wahl <Nr>` / `sit zu` | Sitzung anlegen / öffnen / schließen |
| `sit loeschen <Nr> ja` | Sitzung löschen |
| `sit pl <Nr> ja` | einzelne Pressung der aktiven Sitzung löschen (auch per Knopf in den Details der Patrone) |
| `mp anfahrt <mm>` / `mp vpress <mm/s>` / `mp halt <ms>` | Anfahrpunkt (0–45 mm, Standard 5), Pressgeschwindigkeit, Haltezeit (danach `s`) |
| `mp vanfahrt <mm/s>` / `mp vrueck <mm/s>` | Pressen: Anfahrt bis zum Anfahrpunkt und Rückfahrt (0,1–50 mm/s, Standard je 3) |

### Aufzeichnung am PC über USB

Die Weboberfläche zeigt 50 zusammengefasste Punkte pro Sekunde. Für jeden einzelnen Messwert das PC-Programm
verwenden. Es schaltet die Firmware in den Binärmodus und zeichnet auf Wunsch in eine CSV-Datei auf.

```
pip install pyserial numpy pyqtgraph PyQt5
python tools/waegezelle_plot.py                 # Port wird automatisch gesucht
python tools/waegezelle_plot.py --port COM5 --rate 2000 --fenster 10
```

Der serielle Monitor muss dabei geschlossen sein. Weboberfläche und PC-Programm können gleichzeitig laufen.

### Steifigkeitsprüfung bis 20 kg

Im Browser: Knopf **„Steifigkeit prüfen …“** unter Waage & Antrieb (`/geraet`, Karte Antrieb), siehe
[help.md](help.md#steifigkeit-prüfen). Über USB ohne Browser: `tools/steifigkeit_pruefen.py` belastet die Zelle über den Antrieb schrittweise bis zur Zielkraft (Standard 20 kg)
und wieder zurück. An jedem Punkt steht der Antrieb, die Kraft wird gemittelt. Ausgabe: Steifigkeit in kg/mm
(Ausgleichsgerade ab 20 % der Spitzenkraft), Linearität, Hysterese (Be- gegen Entlastung) und Nullpunktrückkehr.
Werkzeug auf der Zelle, **ohne Werkstück**; ist der Hub noch nicht kalibriert, fragt das Skript und führt `mot kal`
aus. Während der Prüfung steht `mp fmax` auf Ziel + 10 %, die Firmware stoppt jede Abwärtsfahrt dort. Danach
werden `fmax` und der Ausgabemodus zurückgesetzt (nicht gespeichert). Strg+C sendet `x` und entlastet.
Die Belastungskurve (aus dem Browser übernommen oder als CSV geladen) nutzt die Hauptseite, um die Nachgiebigkeit der
Maschine vom Weg abzuziehen (Karte Auswertung, „Nachgiebigkeit abziehen“).

```
pip install pyserial numpy matplotlib
python tools/steifigkeit_pruefen.py                       # 20 kg, Port automatisch
python tools/steifigkeit_pruefen.py --ziel 20000 --punkte 20 --csv steif.csv --plot
python tools/steifigkeit_pruefen.py --k-min 100 --hyst-max 2 --null-max 50   # mit Grenzwerten, Exit-Code 0/1
```

`--help` zeigt alle Optionen (Schrittweiten, Beruhigungs- und Messzeit, `--max-weg`, `--kal` erzwingt `mot kal`).
Der serielle Monitor muss geschlossen sein.

## Beispielmessung: Rauschen nach Datenrate

Unbelastete Zelle in der Presse, Motor eingeschaltet (stehend), WLAN an, PGA 64, Faktor 11,62 Counts/g, je 3 s
(Rauschvergleich der Weboberfläche bzw. `nv`):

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

Der Programmcode liegt in `src/`; die Arduino IDE übersetzt diesen Ordner automatisch mit.

```
Waegezelle_Test/
├── Waegezelle_Test.ino        setup/loop (Kern 0) und setup1/loop1 (Kern 1)
├── wlan_zugang.beispiel.h     Vorlage für wlan_zugang.h (optionale WLAN-Vorgabe für die Entwicklung)
├── LICENSE                    GPL-3.0-or-later (Software, Doku)
├── LICENSE-HARDWARE           CERN-OHL-S-2.0 (Platine, 3D-Druckteile)
├── src/
│   ├── konfig.h               Pins, Referenz, Nennlast, Grenzwerte
│   ├── adc.*                  ADS1256-Objekt, Postfach Kern 0 → Kern 1, Init, Datenrate
│   ├── verarbeitung.*         Messwerte abholen, Überlast-/Übersteuerungswarnung, DRDY-Timeout
│   ├── filter.*               Glättung (gleitender Mittelwert über eine Zeit)
│   ├── statistik.h            Welford-Statistik, Ergebnis einer Rauschmessung
│   ├── auftraege.*            Tara, Kalibrierung, Rauschanalyse, Rauschvergleich
│   ├── usb_ausgabe.*          Ausgabemodi lesbar/CSV/Plotter/binär, #CFG-Zeile
│   ├── befehle.*              Befehle aus seriellem Monitor und Weboberfläche
│   ├── motor.*                Antrieb auf Kern 0: Parameter, Sicherheitsprüfungen, Meldungen
│   ├── einstellungen.*        Einstellungen im Flash (/einst.bin, Rückfall EEPROM): Tara, Faktor, Antrieb;
│   │                          WLAN-Zugangsdaten (/wlan.bin)
│   ├── meldung.*              Meldungen an USB und Web-Protokoll
│   ├── archiv.h               Los-Archiv (.wza): Aufbau, stückweiser Leser (Export/Import)
│   ├── pruefsumme.*           CRC-32 (Flash) und CRC-8 (Binärrahmen)
│   ├── rahmen.h               USB-Binärrahmen (Modus 4)
│   ├── welford.h              Welford-Statistik (Mittelwert, Streuung)
│   ├── watchdog.*             Hardware-Watchdog für Kern 0, Herzschlag-Überwachung von Kern 1, Stapelbelegung
│   ├── presse.*               Pressvorgang: Startprüfung, Kraft-Weg-Kurve, Kennwerte
│   ├── sitzungen.*            Sitzungen und Pressungen im Flash (LittleFS)
│   ├── treiber/
│   │   ├── ADS1256.*          RDATAC-Dauerbetrieb, Interrupt (im RAM), Ringpuffer, Lückenerkennung
│   │   ├── Antrieb.*          HB808C: PWM-Schritte, Rampen, Endpunkt-Kalibrierung, Kraftüberwachung
│   │   └── SensorWaechter.h   Sensorfehler: Messwert übersteuert oder eingefroren
│   └── web/
│       ├── wlan.*             WLAN-Verbindung, mDNS, Einrichtungs-Hotspot, Befehl 'wlan'
│       ├── wlan_web.cpp       Routen der WLAN-Seite, Umleitung der Hotspot-Anfragen
│       ├── webserver.*        HTTP-Routen, JSON für /daten
│       ├── presse_web.cpp     Routen der Hauptseite (/, /presse), Sitzungen, Export
│       ├── livedaten.*        Diagrammpunkte und Live-Statistik
│       └── seiten/            webui.h (Waage & Antrieb), presse.h (Hauptseite: Setzen, Auswertung, Einstellungen), wlan_seite.h (WLAN), webstil.h,
│                              sprache.h (DE/EN); gz/ = gzip-Fassungen, die die Firmware ausliefert
├── tools/waegezelle_plot.py   PC-Programm für Live-Anzeige und Aufzeichnung über USB
├── tools/steifigkeit_pruefen.py  Steifigkeitsprüfung bis 20 kg (Kraft-Weg, Linearität, Hysterese) über USB
├── tools/motortest/          eigener Sketch nur für den Antrieb (Fehlersuche, OHNE Kraftüberwachung;
│                             Befehle über seriellen Monitor/Plotter, 'h' = Hilfe)
├── tools/sprache_pruefen.py   prüft, ob jeder Text der Weboberfläche eine englische Übersetzung hat
├── tools/ram_pruefen.py       prüft nach dem Übersetzen, dass die Interrupt-Routinen nichts im Flash aufrufen
├── tools/seiten_packen.py     erzeugt src/web/seiten/gz/ aus den Seiten (nach jeder Seitenänderung ausführen)
├── tests/host/                Tests der hardwareunabhängigen Logik auf dem PC (sh tests/host/run.sh)
├── .github/workflows/         CI: Tests, Übersetzungen, Übersetzen ohne Warnungen, RAM-Grenze, Interrupt-Code im RAM
├── docs/                      Verdrahtungsplan, Hardwaredaten (hardware.md / hardware.en.md)
└── pcb/                       Steuerplatine (KiCad 10, Entwurf): steuerplatine/ wird von werkzeug/platine_erzeugen.py erzeugt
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
Umrechnungsgrößen (Datenrate, µV pro Count, Tara, Faktor) und wird nach jeder Änderung gesendet:

```
Gramm = (Counts − tara) / faktor
µV    = Counts × uv_count
```

**USB, CSV-Modus (`m 2`):** `seq,t_us,roh` mit Ganzzahlen.

**HTTP:**

| Adresse | Inhalt |
|---|---|
| `GET /` (auch `/presse`) / `GET /geraet` | Hauptseite / Waage & Antrieb, gzip-komprimiert (`Content-Encoding: gzip`). Auch während der Antrieb fährt: der Pico sendet in Stücken von 2 KB und leert dazwischen die Puffer für Messwerte und Pressaufzeichnung. Die Hauptseite fragt vor dem Verlassen nach, solange der Antrieb fährt (die Rohdaten der laufenden Pressung im Browser wären sonst unvollständig). |
| `GET /stil.css` / `GET /sprache.js` | gemeinsames Stylesheet / Sprachwahl mit den englischen Texten beider Seiten (gzip, 5 min zwischengespeichert) |
| `GET /daten?p=<punkt>&l=<log>` | JSON: Konfiguration, Diagrammpunkte (Zeit, Mittel, Min, Max, geglättet), Statistik, neue Protokollzeilen |
| `POST /cmd` mit `c=<befehl>` | führt einen Befehl aus (Kopfzeile `X-Waegezelle: 1` nötig, siehe unten) |
| `GET /presse/status` | JSON: Bereitschaft, Antrieb, aktive Sitzung, Live-Kurve, Rohdatenstand, neue Protokollzeilen |
| `GET /presse/roh?id=&ab=` | binär: jede Probe der laufenden/letzten Pressung ab Probe `ab` (Kopf 48 Byte + 8 Byte je Probe, Format in `src/web/presse_web.cpp` und `src/presse.h`) |
| `GET /sitzungen` | JSON: alle Sitzungen und Speicherbelegung |
| `GET /sitzung/index?id=` / `GET /sitzung/presse?id=&nr=` | binär: Köpfe aller Pressungen / eine Pressung (Format in `src/sitzungen.h`) |
| `GET /sitzung/export?id=&f=csv\|json` | Export zum Herunterladen (JSON enthält unter `sitzung.zusatz` die Zusatzdaten) |
| `GET /sitzung/archiv?id=` | Los-Archiv `los_NNNN.wza`: alle Dateien des Los-Ordners unverändert (Aufbau siehe unten); 409, solange der Antrieb fährt |
| `POST /sitzung/import` | Rumpf = Los-Archiv (`application/octet-stream`), Kopfzeile `X-Waegezelle: 1` → `{"ok":1,"id":<Nr>}` bzw. 422 (Grund im Protokoll). Die alte Nummer wird übernommen, wenn sie frei ist, sonst die nächste freie; das aktive Los bleibt |
| `GET /sitzung/zusatz?id=` / `POST /sitzung/zusatz?id=` | Zusatzdaten der Hauptseite (`/s/<id>/zusatz.json`: Ladedaten, Sortierung, nächste Hülsennummer, je Pressung Hülse/v0/CBTO/Flieger/Bemerkung) lesen (`{}` ohne Datei) bzw. ersetzen: Rumpf = JSON-Objekt als `text/plain`, höchstens 16 KB, Kopfzeile `X-Waegezelle: 1`; 409, solange der Antrieb fährt |
| `POST /sitzung` mit `a=neu\|wahl\|zu\|aendern\|loeschen\|presse_loeschen` | Sitzungen verwalten, `presse_loeschen` mit `id` und `nr` löscht eine Pressung (Kopfzeile `X-Waegezelle: 1`) |
| `POST /zeit` mit `t=<unix>&tz=<min>` | Uhrzeit vom Browser (Kopfzeile `X-Waegezelle: 1`) |
| `GET /wlan` | WLAN-Seite; über den Einrichtungs-Hotspot die einzige Seite (alles andere: Umleitung 302 dorthin) |
| `GET /wlan/status` | JSON: Hotspot (`hs`, `hsssid`, `hsip`, `aus` = s bis zum Schließen), Verbindung (`verb`, `ssid`, `ip`, `name`, `rssi`), `fehler` (1 Netz nicht gefunden, 2 Passwort falsch, 3 fehlgeschlagen). Das Passwort wird nie gesendet. |
| `GET /wlan/netze` | JSON: Ergebnis der Netzsuche, `[ssid, rssi, offen]` je Netz (`{"such":1}`, solange sie läuft) |
| `POST /wlan` mit `a=suchen\|speichern\|hotspot_an\|hotspot_aus\|vergessen` | Netzsuche starten, Zugangsdaten speichern (`ssid`, `pw` – fehlt es, bleibt das bisherige –, `name`), Hotspot öffnen/schließen, Zugangsdaten löschen (Kopfzeile `X-Waegezelle: 1`) |

Schreibende Anfragen (`POST /cmd`, `/sitzung`, `/sitzung/zusatz`, `/sitzung/import`, `/zeit`, `/wlan`) müssen die Kopfzeile `X-Waegezelle: 1` mitschicken, sonst
antwortet der Pico mit 403. Ein Browser setzt eine solche Kopfzeile für eine fremde Webseite nur nach einer
CORS-Vorabfrage, die der Pico nie erlaubt. So kann keine andere Webseite (Link, Bild, Formular) einen Befehl oder
eine Fahrt auslösen. Von der Kommandozeile:

```
curl -X POST -H "X-Waegezelle: 1" --data "c=i" http://waegezelle.local/cmd
```

**Los-Archiv (`.wza`, `src/archiv.h`):** alle Dateien von `/s/<id>/` unverändert (little-endian). Kopf 16 Byte:
`"WZA1"` | Version u16 (1) | Anzahl Dateien u16 | Summe der Dateigrößen u32 | Nummer des Loses u16 | 0 u16. Dann je
Datei: Name (16 Byte, mit `\0` aufgefüllt, `[a-z0-9._]`) | Größe u32 | Inhalt | CRC-32 des Inhalts. `meta.bin` steht
zuerst. Der Import schreibt in einen neuen Ordner mit der Marke `import.lauf` und legt `meta.bin` (mit der neuen
Nummer) erst zuletzt an; eine nach Stromausfall stehengebliebene Marke räumt der nächste Start weg. Sichern und
Einspielen von der Kommandozeile:

```
curl -o los_0007.wza "http://waegezelle.local/sitzung/archiv?id=7"
curl -X POST -H "X-Waegezelle: 1" -H "Content-Type: application/octet-stream" --data-binary @los_0007.wza http://waegezelle.local/sitzung/import
```

## Hinweise

- Die Weboberfläche hat **keinen Passwortschutz**. Jeder im selben WLAN kann tarieren, kalibrieren, die
  Datenrate ändern und den Antrieb fahren. Die Kopfzeile `X-Waegezelle` schützt nur vor fremden Webseiten im
  Browser, nicht vor Programmen im Netz. Die Presse daher nur in einem eigenen, vertrauenswürdigen WLAN betreiben.
- Beim Speichern (`s`) und bei Ratenwechseln gehen kurz Messwerte verloren; sie werden gezählt.
- `wlan aus` lässt sich nur über USB rückgängig machen.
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
- **Tests:** `sh tests/host/run.sh` (braucht g++, unter Windows z. B. in WSL) prüft CRC, Binärrahmen, Statistik und
  die Sensorfehler-Erkennung auf dem PC. `python tools/sprache_pruefen.py` prüft, ob jeder Text der Weboberfläche
  eine englische Übersetzung hat. Die GitHub-Action `.github/workflows/firmware.yml` führt diese Prüfungen aus und
  übersetzt die Firmware; sie schlägt bei Compiler-Warnungen, mehr als 410 000 Byte statischem RAM, veralteten
  gzip-Seiten (`python tools/seiten_packen.py --pruefen`) oder einem Aufruf in den Flash aus Interrupt-Code fehl (`python tools/ram_pruefen.py <build-ordner>` nach
  `arduino-cli compile --build-path <build-ordner>`).

## Lizenz

- **Software** (Firmware `Waegezelle_Test.ino`, `src/`, `tools/`, `tests/`, `pcb/werkzeug/`): GNU General Public
  License v3.0 oder neuer (`GPL-3.0-or-later`), siehe [LICENSE](LICENSE).
- **Hardware** (Steuerplatine `pcb/steuerplatine/`, 3D-Druckteile `3dprint/`): CERN Open Hardware Licence v2 –
  Strongly Reciprocal (`CERN-OHL-S-2.0`), siehe [LICENSE-HARDWARE](LICENSE-HARDWARE).
- **Dokumentation** (`*.md`, `docs/`): wie die Software, GPL-3.0-or-later.

Copyright © 2026 EggCe
