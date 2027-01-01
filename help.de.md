# Hilfe & Tipps – EcklC OpenSmartPress

[English](help.md) · **Deutsch**

Diese Seite erklärt jeden Regler und jede Kennzahl der Weboberfläche und gibt Empfehlungen für typische Aufgaben.
Alle Werte beziehen sich auf den Aufbau: 50-kg-Wägezelle mit 1,0–2,0 mV/V, 5,00 V Speisung aus dem LT3042,
ADS1256 mit PGA 64. Verdrahtung, Datenformate und Dateiaufbau stehen in der [README](README.de.md).

**Inhalt:** [Schnellstart](#schnellstart) · [Einrichtung](#einrichtung) · [Signalweg](#signalweg) · [Regler](#regler) ·
[Kennzahlen](#kennzahlen) · [Datenrate](#datenrate) · [Tipps](#tipps) · [Kalibrieren](#kalibrieren) ·
[Antrieb](#antrieb) · [Pressen](#pressen) · [Befehle](#befehle)

---

## Schnellstart

### Empfohlene Grundeinstellung zum Wiegen

| Einstellung | Wert | Warum |
|---|---|---|
| Datenrate | 2000 SPS | Nach dem Mitteln sind 500–15000 SPS gleich genau (σ @10 SPS 0,4–0,5 g); 2000 SPS liegt darin und belastet Pico und WLAN wenig. |
| Glättung | 0,5 s | Ruhige Anzeige, reagiert trotzdem nach etwa 0,25 s auf Laständerungen. |
| Statistik | 2–5 s | Genug Werte für ein stabiles σ, aber kurz genug, um Änderungen zu sehen. |
| Fenster | 10 s | Zeigt Einschwingen und Drift, ohne dass Details verschwinden. |
| Min/Max-Band | an | Zeigt die Rauschbreite um die Linie. |

### Ablauf nach dem Einschalten

1. Gerät **15–30 Minuten warmlaufen** lassen. Zelle, Referenz und ADC driften in der ersten Zeit am stärksten.
2. Datenrate und Glättung wie oben einstellen.
3. Zelle entlasten, kurz warten, bis die Linie ruhig ist, dann **Tara** drücken.
4. Falls noch nicht geschehen: einmal [kalibrieren](#kalibrieren).
5. Mit `s` speichern. Gespeichert werden Tara, Faktor, Glättung, Datenrate und Ausgabemodus.

### WLAN einrichten

Ohne gespeichertes Netz öffnet die Waage das offene WLAN **`OpenSmartPress-XXXX`**. Damit verbinden, die
Einrichtungsseite öffnet sich von selbst (sonst `http://192.168.42.1/wifi`): **Netze suchen**, Netz wählen,
Passwort eingeben, **Speichern und verbinden**. Steht die Verbindung, schließt der Hotspot nach 60 s; die Waage ist
dann unter `http://opensmartpress.local` (bzw. dem eingestellten Gerätenamen) erreichbar.

- **Netz wechseln:** Einstellungen › **WLAN einstellen** (Seite `/wifi`).
- **Hotspot erzwingen**, z. B. wenn das alte Netz nicht mehr da ist: beim Einschalten START und STOPP gedrückt
  halten. Ist das eingestellte Netz 2 Minuten nach dem Einschalten nicht erreichbar, öffnet er sich auch von selbst.
- Über den Hotspot ist nur die WLAN-Seite erreichbar. Er hat kein Passwort – nur zur Einrichtung offen lassen.
- Nur 2,4-GHz-Netze. Mehrere Waagen im selben Netz brauchen verschiedene Gerätenamen.

---

## Einrichtung

### Erste Inbetriebnahme

Bei der ersten Inbetriebnahme führt der **Einrichtungs-Assistent** (`http://opensmartpress.local/setup`) durch
alles, was die Presse braucht. Solange die Einrichtung nicht abgeschlossen ist, öffnet ihn die Hauptseite von
selbst; **Später** schließt ihn für diesen Browser-Tab. Das Setzen sperrt die Firmware, bis Waage und Antrieb
eingerichtet sind – das Überspringen des Assistenten umgeht das nicht. Erneut durchlaufen (neue Wägezelle, andere
Spindel, geänderte Verdrahtung): Einstellungen › **Einrichtung starten**.

Die Leiste oben zeigt alle Schritte; ein Haken heißt erledigt. Zu jedem Schritt kann man zurückspringen.

| Schritt | Was passiert | Sicherheit |
|---|---|---|
| 1 Sicherheit | Hinweise lesen und bestätigen: fest verdrahteter Not-Aus in Reichweite, keine Patrone und keine Hülse in der Presse, Hände aus dem Bereich unter dem Presskopf. | Nötig für jede Fahrt im Assistenten (je Browser-Tab). |
| 2 WLAN | Zeigt Netz, Verbindung und Adresse. „WLAN ändern …“ öffnet `/wifi` und führt zurück. | – |
| 3 Waage | Datenrate 2000 SPS (wird automatisch gesetzt), Tara mit eingesetzter Matrize, Prüfgewicht (möglichst ≥ 5 kg) und **Kalibrieren**, dann Gewicht abnehmen: die Anzeige muss wieder etwa 0 g zeigen. **Stimmt – speichern** legt Tara und Faktor ab. Die Empfindlichkeit in mV/V wird auf Plausibilität geprüft (üblich 1–2 mV/V). | Ohne kalibrierte Waage fährt der Antrieb überhaupt nicht. |
| 4 Antrieb | Pulse pro Motorumdrehung (DIP-Schalter SW1–4 des HB808C, Steuerplatine: 4000), Spindelsteigung (SFU1605: 5 mm) und Übersetzung ergeben die Schritte pro mm. Dazu: nutzbarer Hub (weiteste Fahrt der Hub-Kalibrierung), Maximalkraft, ENA und ALM. **Übernehmen und speichern**. | Die Maximalkraft stoppt jede Abwärtsfahrt sofort. Ohne ENA kommt eine Rückfrage. |
| 5 Antrieb prüfen | Checkliste abhaken (Presskopf ≥ 15 mm vom oberen Anschlag und von der Matrize). **2 mm nach oben fahren** und angeben, wohin sich der Presskopf bewegt hat – ging er nach unten, wird die Richtung umgestellt und der Test wiederholt. **10 mm nach oben fahren**, den Weg mit Messschieber oder Lineal messen und eintragen – weicht er mehr als 0,2 mm ab, werden die Schritte pro mm korrigiert und der Test wiederholt. **Antrieb geprüft** bestätigt (`setup drive ok`). Tippknöpfe erscheinen erst, wenn die Richtung feststeht. | Ohne diese Bestätigung verweigert die Firmware Hub-Kalibrierung und Setzen. Eine spätere Änderung von Schritten/mm oder Richtung setzt sie zurück. |
| 6 Hub | Rückstellweg über der Matrize („Danach stehen bleiben über der Matrize“), Checkliste (Matrize eingesetzt, nichts im Pressbereich), **Hub kalibrieren**. Zeigt Kontakttiefe und Endpunkt; schlägt es fehl, nennt ein Hinweis den Grund (kein Kontakt im Hub, Maximalkraft vor dem Kontakt). | Der Antrieb fährt langsam mit Kraftüberwachung nach unten; STOPP-Leiste, Esc und STOPP-Taster halten an. |
| 7 Fertig | **Einrichtung abschließen** (`setup done` + `s`). | – |

**Nach jedem Einschalten** (Ansicht Setzen): mit eingesetzter Matrize tarieren, dann Hub kalibrieren – die
Position des Antriebs ist nach dem Ausschalten unbekannt. „Hub kalibrieren“ fragt dort vorher nach.

### Entwicklermodus

Einstellungen › **Entwicklermodus** (je Browser gespeichert) zeigt zusätzlich die Simulation, die Seite
**Waage & Antrieb** (`/device`) und das Protokoll mit Befehlszeile. Ohne ihn sehen Bediener nur, was die Produktion
braucht; `/device` leitet zu den Einstellungen um. Gedacht für Inbetriebnahme, Fehlersuche und Rauschmessungen.

### Firmware aktualisieren

Einstellungen › **Firmware** zeigt die installierte Version. Neue Versionen erscheinen als `.uf2`-Datei unter
[GitHub-Releases](https://github.com/EggCe/OpenSmartPress/releases). Aufspielen ohne Arduino IDE: Antrieb steht (am sichersten: 24 V des Treibers aus),
**BOOTSEL** am Pico gedrückt halten, USB anschließen, Datei auf das Laufwerk **RP2350** ziehen – der Pico startet
von selbst neu. Lose und Einstellungen bleiben im Dateisystem des Flashs; wichtige Lose trotzdem vorher
exportieren. Details: [README](README.de.md#firmware-aufspielen-uf2).

---

## Signalweg

### Vom Gewicht zur Zahl

**Wägezelle** (Vollbrücke 350 Ω, bei 50 kg 5–10 mV = 1,0–2,0 mV/V × 5 V)
→ **ADS1256** (24 Bit, PGA 64, Messbereich ±78,125 mV, 1 Count = 9,313 nV)
→ **Pico, Kern 1** (liest jeden Wert sofort nach dem DRDY-Signal und puffert ihn)
→ **Pico, Kern 0** (Glättung, Statistik, Überlastwarnung, WLAN und USB)
→ **Browser / USB** (Waage & Antrieb 50 Punkte pro Sekunde, Hauptseite beim Setzen jeder einzelne Wert, über USB jeder einzelne Wert)

Bei 50 kg nutzt das Signal nur etwa ein Achtel des ADC-Bereichs. Der Rest ist Reserve, damit auch Überlast
noch gemessen werden kann.

Umrechnung: `Gramm = (Counts − Tara) / Faktor` und `µV = Counts × 0,0093132`.
Tara ist der Nullpunkt in Counts, der Faktor sind Counts pro Gramm (zuletzt etwa 10,06).

---

## Regler

### Aufbau der Oberfläche

Die Hauptseite `http://opensmartpress.local/` hat drei Ansichten (Navigation oben):

- **Setzen** – Setzkurve, Ergebnis der letzten Patrone (Klasse, Halsdruck, Lage im Toleranzfeld, Losfortschritt),
  Bereitschaft als Checkliste (Matrize tariert, Hub kalibriert, Los gewählt), nächste Hülse Nr., START/STOPP,
  Ladedaten kurz, Tabelle der Patronen und Details der ausgewählten Patrone.
- **Auswertung** – Sortierung und Verteilung, „Lohnt das Sortieren?“ (Kennwert ↔ v0, Chronograph-Import), Serien,
  Trend, Statistik des Loses, Ladedaten, Lose vergleichen und Lose verwalten.
- **Einstellungen** – Einrichtungs-Assistent, Setzablauf (Wege, Geschwindigkeiten, Kontakt, Maximalkraft,
  Haltezeit), Auswertung, Darstellung, WLAN und Entwicklermodus; im [Entwicklermodus](#entwicklermodus) zusätzlich
  Simulation, Protokoll mit Befehlszeile und der Weg zu **Waage & Antrieb** (`/device`).

Begriffe: Pressung = **Patrone**, Sitzung = **Los**, Werkzeug = **Matrize**; Hersteller-Lose von Geschoss und Hülse
heißen **Charge**. Befehle und Protokoll behalten die technischen Namen (`batch`, `press`). Es gibt keinen Zugriffsschutz.

**Farbschema:** Sonne/Mond oben rechts schaltet zwischen hell und dunkel; unter Einstellungen › Darstellung gibt es
zusätzlich „System“ (folgt dem Gerät, Standard). Der Browser merkt sich die Wahl für alle Seiten.

Auf allen Seiten gilt:

- **STOPP-Leiste** – Solange der Antrieb fährt, steht unten in der Mitte eine Leiste mit Zustand, Position, Kraft
  und **STOPP**, auch wenn weiter unten gescrollt ist. Die Taste **Esc** hält ebenfalls an.
- **Rückmeldungen** – Nach einem Knopfdruck erscheint die Antwort des Pico einige Sekunden unten rechts
  (gelb = Hinweis, rot = Fehler). Fehlermeldungen des Pico erscheinen dort immer. Alles steht weiterhin im Protokoll.
- **Keine Verbindung** – Antwortet der Pico länger als etwa 1 s nicht, erscheint oben ein roter Balken und alle
  Befehlsknöpfe außer STOPP sind gesperrt, bis die Verbindung wieder steht.
- **Neuladen während der Fahrt** – Alle Seiten lassen sich jederzeit laden, auch während einer Pressung (die
  Pico-Kurve bleibt vollständig). Nur die Hauptseite fragt vor dem Neuladen oder Verlassen nach, solange der Antrieb
  fährt, weil die Rohdaten der laufenden Pressung im Browser sonst unvollständig bleiben.
- **Sprache** – **DE / EN** schaltet die Oberfläche sofort und ohne Neuladen um (also auch während einer Pressung).
  Zahlen, Datum und die CSV-Exporte des Browsers folgen der Sprache. Protokoll, Meldungen des Pico und Befehle
  sind immer englisch.
- Über unterstrichene Begriffe (z. B. Kennwerte) fahren zeigt eine kurze Erklärung.

### Waage & Antrieb (`/device`)

Nur im [Entwicklermodus](#entwicklermodus), über Einstellungen › Waage & Antrieb. Oben stehen Live-Waage und Messeinstellungen, darunter der Verlauf,
der Antrieb, Live-Statistik und Protokoll.

| Regler | Was er tut | Tipp |
|---|---|---|
| Datenrate | Wie oft der ADC pro Sekunde misst (2,5 bis 30000 SPS). Nach jedem Wechsel kalibriert sich der ADC kurz selbst. | Siehe [Datenrate](#datenrate). Für Wägungen 2000 SPS. |
| Anzeige | Einheit für Gewichtsanzeige und Diagramm: Gramm, µV (Brückenspannung) oder Counts (Rohwert). | µV und Counts helfen bei der Fehlersuche, weil sie nicht von Tara und Faktor abhängen. |
| Fenster | Wie viele Sekunden das Diagramm zeigt (1–600 s). | Kurz (2–5 s) für schnelle Vorgänge, lang (60 s und mehr) für Drift. |
| Glättung | Gleitender Mittelwert über die gewählte Zeit. Wirkt auf die Gewichtsanzeige und die grüne Linie, nicht auf die Statistik. | Die Anzeige hinkt etwa um die halbe Glättungszeit hinterher. |
| Rohsignal | Blendet die blasse, ungeglättete Linie ein oder aus. | Aus, wenn nur der geglättete Verlauf interessiert. |
| Statistik | Über wie viele Sekunden die Live-Statistik gerechnet wird. Danach beginnt eine neue Runde. | 2–5 s für den Alltag, 30–60 s für genaue Rauschwerte. |
| Min/Max-Band | Grüne Fläche zwischen kleinstem und größtem Rohwert je Diagrammpunkt (je 20 ms). | Wird das Band plötzlich breiter, kommt eine Störung dazu. |
| Pause | Friert den angezeigten Verlauf ein. Die Messung läuft weiter. | Im angehaltenen Verlauf kann weiter gezoomt und verschoben werden. |
| Y-Skala | **Auto** passt die Achse laufend an. **Auto mit Null** hält die Null-Linie im Bild. **Fest** nutzt die Werte für „von“ und „bis“ in der gewählten Einheit. | Im Diagramm: Mausrad zoomt um den Mauszeiger, Ziehen verschiebt, Doppelklick schaltet auf Auto. Bei fester Skala zeigt „▲ Werte darüber“ bzw. „▼ darunter“, dass etwas abgeschnitten ist. Beim Wechsel der Einheit springt die Skala auf Auto. |
| Tara | Mittelt etwa 2 s und setzt diesen Wert als Nullpunkt. | Nur bei entlasteter, ruhiger Zelle drücken. |
| Einrichtung | Öffnet den [Einrichtungs-Assistenten](#einrichtung) (`/setup`). | – |
| Speichern | Speichert Tara, Faktor, Glättung, Datenrate und Ausgabemodus dauerhaft (wie `s`). | Ohne Speichern gelten Änderungen nur bis zum Neustart. |
| Rauschtest | Misst etwa 5 s ungeglättet und schreibt eine ausführliche Rauschanalyse ins Protokoll. | Zelle dabei nicht berühren. |
| Rauschvergleich | Misst nacheinander bei mehreren Datenraten und gibt eine Vergleichstabelle aus. | Dauert etwa 25 s. Danach wird die vorherige Datenrate wiederhergestellt. |
| Info | Schreibt den aktuellen Gerätestatus ins Protokoll. | Zeigt auch verlorene Werte und die WLAN-Verbindung. |
| Auftrag abbrechen | Bricht Tara, Kalibrierung oder Rauschtest ab (wie STOPP, hält also auch den Motor an). | Läuft nichts, schaltet er die USB-Ausgabe aus. |
| CSV speichern | Lädt die Diagrammdaten herunter: Zeit, Mittel, Min, Max und geglätteter Wert, 50 Zeilen pro Sekunde. | Das Diagramm enthält 50 zusammengefasste Punkte pro Sekunde, nicht jeden einzelnen Messwert. |

---

## Kennzahlen

### Live-Statistik

Die Statistik rechnet mit **jedem einzelnen, ungeglätteten Messwert** der letzten Statistik-Runde,
nicht mit den 50 Diagrammpunkten pro Sekunde. Sie zeigt also, was der ADC wirklich liefert.

- **Mittelwert** – Durchschnitt aller Werte der Runde, in Counts, µV und Gramm.
- **Std.-Abw. σ** – Standardabweichung, also das typische Rauschen **eines einzelnen Messwerts**. Etwa zwei Drittel
  aller Werte liegen innerhalb ±1 σ um den Mittelwert. Steigt mit der Datenrate, weil der ADC bei hoher Rate weniger
  intern mittelt. Deshalb allein kein gutes Maß für die Ablesegenauigkeit.
- **Spitze-Spitze** – Abstand zwischen kleinstem und größtem Wert der Runde. Etwa 6–7 σ bei reinem Rauschen;
  deutlich mehr deutet auf Ausreißer, Stöße oder Störungen hin.
- **σ @10 SPS** – Streuung der Mittelwerte über je 0,1 s. Das ist **die wichtigste Zahl zum Vergleichen von
  Datenraten**, weil sie bei jeder Rate dasselbe misst: wie genau ein 0,1-s-Mittel ist. Sie ist gemessen, nicht
  geschätzt, enthält also auch langsames Rauschen und Drift. 50-Hz-Brummen fällt heraus, weil 0,1 s genau
  5 Netzperioden sind.
- **σ geglättet** – Streuung des geglätteten Werts, also **wie ruhig die Gewichtsanzeige mit der gewählten Glättung
  ist**. Erscheint nur bei eingeschalteter Glättung. Bei rein zufälligem Rauschen sinkt sie mit der Wurzel der
  Glättungszeit: viermal so lange glätten halbiert das Rauschen. Langsame Drift entfernt die Glättung nicht.
- **Effektive Auflösung** – `ENOB = log2(2²⁴ / σ)`, in Bit, bezogen auf den vollen ADC-Bereich ±78,125 mV.
  Jedes Bit mehr halbiert das Rauschen.
- **Rauschfrei** – `log2(2²⁴ / (6,6 × σ))`. Innerhalb ±3,3 σ liegen 99,9 % aller Werte; so viele Bit sind praktisch
  ohne Flackern ablesbar. Immer etwa 2,7 Bit weniger als die effektive Auflösung.
- **Bezogen auf Nennlast** – `50 000 g / σ in Gramm`: in wie viele unterscheidbare Schritte sich der Bereich 0–50 kg
  teilen lässt. Aussagekräftiger als die effektive Auflösung, weil die Zelle nur ein Achtel des ADC-Bereichs nutzt.
  Die Zeile „Nach Mittelung auf 10 SPS“ rechnet dasselbe mit σ @10 SPS.
- **Rate gemessen** – Tatsächliche Datenrate aus den Zeitstempeln. Kleine Abweichungen vom Sollwert (unter 0,01 %)
  kommen vom Quarz und sind normal.
- **verloren** – Wandlungen, die nicht gelesen wurden. Kurze Lücken entstehen beim Speichern (`s`), beim Ratenwechsel
  und beim Registerlesen. Steigt der Zähler im normalen Betrieb, ist die Datenrate zu hoch für die Verarbeitung.
- **ÜBERSTEUERT** – Der ADC war am Anschlag. Bei einer Wägezelle heißt das fast immer: Ader gebrochen, Kurzschluss
  oder fehlende Speisung. Werte aus dieser Runde nicht verwenden.

### Statusanzeige oben rechts

- **misst** (grüner Punkt): der ADC liefert Werte. Rot heißt angehalten, nicht initialisiert oder keine Verbindung zum Pico.
- **WLAN … dBm**: Signalstärke. Besser als −67 dBm ist gut, schlechter als −80 dBm wird es unzuverlässig.
- **verloren**: Summe aller verlorenen Werte seit dem Start.
- **Auftrag läuft**: Tara, Kalibrierung oder Rauschtest ist aktiv. Andere Befehle werden so lange abgelehnt.

---

## Datenrate

### Mehr Werte, mehr Rauschen pro Wert

Bei niedriger Rate mittelt der ADS1256 intern über viele Abtastungen, jeder Wert ist ruhig. Bei hoher Rate
kommen mehr, aber unruhigere Werte. Entscheidend ist, wie genau das Ergebnis **nach dem Mitteln** ist.
Das zeigt σ @10 SPS.

| SPS | σ Einzelwert | σ @10 SPS | Geeignet für |
|---|--:|--:|---|
| 10–60 | – | – | Langzeitmessung mit wenig Daten. 50 SPS unterdrückt 50-Hz-Netzbrummen besonders gut. |
| 100 | 33,0 Counts · 2,8 g | 0,75 g | Einfache Anzeige, wenig Datenvolumen. |
| 500–1000 | 48,8–63,0 Counts · 4,2–5,4 g | 0,58–0,49 g | Langsame Kraftverläufe. |
| 2000 | 78,2 Counts · 6,7 g | 0,52 g | **Wiegen und Kalibrieren**: so genau wie die höheren Raten, wenig Last. |
| 3750–7500 | 106,8–143,5 Counts · 9,2–12,3 g | 0,42–0,47 g | Schnelle Kraftverläufe, Pressvorgänge. |
| 15000 | 181,7 Counts · 15,6 g | 0,40 g | Sehr kurze Ereignisse (Stöße). Hohe Last für Pico und WLAN. |
| 30000 | 210,3 Counts · 18,1 g | 0,62 g | Nur wenn nötig – mehr Rauschen nach dem Mitteln, höchste Last. |

Werte aus eigenen Messungen (Rauschvergleich mit eingeschaltetem, stehendem Motor, WLAN an, Faktor
11,62 Counts/g, je 3 s). Von 500 bis 15000 SPS sinkt das Rauschen beim Mitteln wie bei reinem Zufallsrauschen
(mit der Wurzel der Anzahl), die Unterschiede liegen in der Messunsicherheit eines 3-s-Laufs (etwa ±13 %).
Für belastbare Zahlen `nv 10 2000 100 2000 100` laufen lassen.

### Quarz und tatsächliche Rate

Die Datenraten heißen nach ihrem Wert beim 7,68-MHz-Quarz des ADS1256-Moduls („Stufe“). Die Steuerplatine hat
einen 8-MHz-Quarz, damit sind alle Raten um den Faktor 8 / 7,68 = 1,0417 höher: Stufe 2000 misst mit 2083 SPS,
30000 mit 31250 SPS. `r` nimmt die Stufe oder die tatsächliche Rate (`r 2000` = `r 2083`), Anzeige, `i` und `#CFG`
zeigen die tatsächliche Rate (`#CFG` zusätzlich `rate_name=` und `clock_hz=`). Die Netzbrumm-Unterdrückung der
langsamen Stufen verschiebt sich mit: Stufe 50 misst mit 52,1 SPS und unterdrückt 50 Hz deutlich schlechter.
Der Quarz steht als `ADS_CLOCK_HZ` in `src/config.h` (Modul: 7680000).

---

## Tipps

**Statisch wiegen**
- 2000 SPS, Glättung 0,5–1 s.
- Gewicht mittig auflegen. Flachmembran-Zellen reagieren auf außermittige Last.
- Nach dem Auflegen 2–5 s warten, bis die grüne Linie flach ist.
- Für die letzte Stelle: Glättung 2 s und auf „σ geglättet“ achten.

**Kraftverläufe und Pressvorgänge**
- 2000–7500 SPS, Glättung aus oder 0,02–0,05 s, sonst werden Spitzen abgeflacht.
- Min/Max-Band an: zeigt Spitzen auch zwischen zwei Diagrammpunkten.
- Fenster 2–10 s, mit Pause eine Stelle ansehen.
- Pressungen: Hauptseite geöffnet lassen, dann bekommt der Browser jeden einzelnen Messwert (siehe [Rohdaten](#rohdaten-im-browser)).

**Glättung richtig wählen**
- Verzögerung ≈ halbe Glättungszeit: bei 2 s reagiert die Anzeige etwa 1 s später.
- Viermal längere Glättung halbiert zufälliges Rauschen.
- Gegen Drift und Kriechen hilft Glättung nicht, nur Tara und Warmlaufen.
- Statistik und Aufträge (Tara, Kalibrierung) rechnen immer mit Rohwerten.

**Stabile Messwerte**
- 15–30 Minuten warmlaufen lassen, dann tarieren.
- Vor jeder Messreihe neu tarieren.
- Nach großer Last kriecht die Zelle einige Minuten nach. Vor dem Tarieren kurz warten.
- Luftzug, Vibration und Temperaturwechsel an der Zelle vermeiden.

**Rauschen messen**
- Zelle unbelastet, nichts berühren, Tisch nicht anstoßen.
- Datenraten abwechselnd messen, z. B. `nv 10 2000 100 2000 100`, damit Drift nicht eine Rate benachteiligt.
- WLAN-Einfluss prüfen: über USB `wifi off`, `nv 5`, dann `wifi on`, `nv 5`.

**Aufbau**
- Geschirmtes Wägezellenkabel, Schirm an J3 Pin 5, getrennt von Motorkabel und Treiber führen.
- Grün/Weiß (AIN0/AIN1, J3 Pin 3/4) bis zur Klemme verdrillt lassen.
- „ÜBERSTEUERT“ bei unbelasteter Zelle: Anschluss der Wägezelle an J3 prüfen (Aderbruch, fehlende Speisung).

> **Überlast:** Ab 50 kg (100 %) erscheint eine Warnung, ab 60 kg (120 %) ein Alarm, und die LED am Pico leuchtet.
> Sofort entlasten. Die Grenzen nutzen den Faktor; ohne Kalibrierung sind sie nur geschätzt.

---

## Kalibrieren

### Faktor bestimmen

Am einfachsten mit dem **Einrichtungs-Assistenten** (Einstellungen › Einrichtung starten bzw. `/setup`,
Schritt „Waage“): Er führt durch Tara, Kalibrieren mit dem bekannten Gewicht, eine Nullkontrolle und Speichern und
zeigt den neuen Faktor mit Empfindlichkeit. Steht beim Setzen „Waage nicht kalibriert“, öffnet der Link dort den
Assistenten. Von Hand bzw. über USB:

1. Datenrate 2000 SPS, Gerät warmgelaufen.
2. Zelle entlasten, warten bis ruhig, **Tara**.
3. Bekanntes Gewicht mittig auflegen, **möglichst 5 kg oder mehr** (10 % der Nennlast). Etwa 10 s warten.
4. Befehl `k 5000 10000` eingeben: Gewicht in Gramm, dann Anzahl Werte (10000 = 5 s bei 2000 SPS).
5. Ergebnis im Protokoll prüfen: Empfindlichkeit 1,0–2,0 mV/V gilt als plausibel, die Unsicherheit des Faktors
   sollte unter 0,05 % liegen.
6. Mit `s` speichern.

Kleine Gewichte funktionieren, aber Fehler wachsen bis 50 kg mit: Bei 100 g wird jeder Fehler etwa 500-fach vergrößert.
Ein Faktor von 10,06 Counts/g entspricht 0,94 mV/V, knapp unter der Angabe der Zelle. Mit einem großen, genau
bekannten Gewicht nachkalibrieren lohnt sich.

Ist die Änderung in Counts schon bekannt, geht es auch direkt: `f <Counts / Gramm>`, z. B. `f 10.06`.

---

## Antrieb

### Closed-Loop-Schrittmotor mit HB808C

Der Pico gibt Schritt- und Richtungsimpulse aus; Encoder und Regelkreis stecken im Treiber. Während jeder
Abwärtsfahrt prüft der Pico **jeden einzelnen Messwert** der Wägezelle und hält den Motor innerhalb eines Schritts
an, sobald Kontakt oder die Maximalkraft erreicht ist. Aufwärts darf der Motor immer fahren.

Alles kommt an die Klemmen der Steuerplatine (Pin-Tabellen in der [README](README.de.md#anschlüsse)):

| Klemme | Signal (Pico) | Hinweis |
|---|---|---|
| J2 1–6 | PUL (GP2), DIR (GP3), ENA (GP4) | Die Platine legt 5 V an PUL+/DIR+/ENA+ und schaltet PUL−/DIR−/ENA− gegen GND. High-Pegel am Pin = Optokoppler an: `mp inv 0` (Standard). |
| J2 6 | ENA (empfohlen) | `mp ena 1` (Opto an = Motor aus). Für den Not-Aus gehört ein Öffnerkontakt des Schützes zwischen ENA− und GND (J2 Pin 8), siehe README. |
| J2 7/8 | ALM (GP5, optional) | Alarmausgang des Treibers (ALM+ / ALM−), z. B. bei Schleppfehler. Mit `mp alm 1` bzw. `2` aktivieren. |
| J4 1 | START-Taster gegen GND (GP6) | Startet eine Pressung (wenn alles bereit ist). |
| J4 2 | STOPP-Taster gegen GND (GP7) | Hält sofort an (Software). Ersetzt keinen Not-Aus. |
| J5 2/3 | Encoder EA+ / EB+ (GP10/GP11, nur zur Fehlersuche) | Je über Spannungsteiler 10 kΩ in Reihe, 20 kΩ nach GND (der Encoder liefert 5 V, der Pico verträgt nur 3,3 V); GND (J5 Pin 6) an EGND. Für den Befehl `enc`, danach wieder abklemmen. |

### Einrichten

1. `mp spmm <Wert>`: Schritte pro mm = Mikroschritte pro Umdrehung × Übersetzung / Spindelsteigung.
   Beispiel: 1600 Schritte, direkt, 5 mm Steigung → `mp spmm 320`. Vorher bewegt sich der Motor nicht.
2. Waage kalibrieren und Datenrate auf 2000 SPS. Ohne kalibrierten Faktor und unter 500 SPS fährt der Antrieb nicht.
3. Richtung prüfen: `mot down 1` muss nach unten fahren (Rechtslauf). Sonst `mp dir 0` bzw. `mp dir 1`.
4. Weg prüfen: `mot down 10` mit dem Messschieber nachmessen, bei Abweichung `spmm` anpassen.
5. Stopp testen: langsam abwärts fahren und von Hand auf die Zelle drücken. Der Motor muss sofort stehen.
6. Mit `setup drive ok` bestätigen und mit `s` speichern. Ohne diese Bestätigung werden `mot cal` und Setzen
   verweigert; eine Änderung von `spmm`, `dir` oder `inv` setzt sie zurück. Der [Einrichtungs-Assistent](#einrichtung)
   führt durch die Schritte 1–6.

### Hub kalibrieren (Endpunkt)

Startet mit dem Knopf **„Hub kalibrieren“** unter Setzen (Checkliste), unter Waage & Antrieb oder `mot cal`. Das Werkzeug liegt auf der Zelle, ohne
Werkstück. Nach jedem Einschalten nötig, weil die Position des Motors dann unbekannt ist.

1. Langsam abwärts (`vsearch`, Standard 1 mm/s), höchstens über den Hub von 45 mm.
2. Steigt die Last um mehr als `contact` (Standard 100 g) gegenüber dem Wert vor der Fahrt, ist der
   **Werkzeug-Endpunkt** erreicht. Er wird der neue Nullpunkt.
3. Weiter bis zum **tatsächlichen Endpunkt**: Kontakt + `over` Schritte (Standard 10), oder früher bei `fmax`
   (Standard und Obergrenze 50 kg).
4. Zurück zur Startposition oder, mit `mp calreturn <mm>` (0–45, Standard 0 = Startposition), nur bis so viele mm
   über den Werkzeug-Endpunkt – auch höher als die Startposition, höchstens aber der nutzbare Hub (`mp stroke`).
   Dort beginnen dann die Pressungen; den Wert
   größer als „Setzen ab“ (`approach`) wählen, sonst entfällt die Anfahrt. Im Protokoll stehen Kontakttiefe, Endpunkt, Kraft am Endpunkt und die Steifigkeit in kg/mm.

Ohne Lastanstieg im ganzen Hub bricht die Fahrt mit „kein Kontakt“ ab. Bei jedem Abbruch bleibt der Motor an der
Abbruchstelle stehen; mit `mot up <mm>` wieder hochfahren.

### Steifigkeit prüfen

Die Steifigkeit aus der Hub-Kalibrierung beruht nur auf den 10 Überlauf-Schritten. Genauer misst der Knopf
**„Steifigkeit prüfen …“** unter Waage & Antrieb (`/device`, Karte Antrieb): Er belastet die Zelle schrittweise bis
zur Zielkraft (Standard 20 kg) und entlastet sie wieder. Das Werkzeug liegt über der Zelle, ohne Werkstück. Die
Waage muss kalibriert sein, Datenrate mindestens 500 SPS.

1. Ist der Hub noch nicht kalibriert, fragt der Dialog und führt zuerst „Hub kalibrieren“ aus.
2. `fmax` wird vorübergehend auf Zielkraft + 10 % gesetzt: Die Firmware stoppt dort jede Abwärtsfahrt, unabhängig
   vom Browser. Danach gilt wieder der alte Wert (nicht gespeichert).
3. Fahrt auf „Abstand“ (Standard 0,1 mm) über den Werkzeug-Endpunkt, Nullkraft messen.
4. Belasten: 0,005-mm-Schritte bis zum Kontakt, danach so große Schritte, dass etwa „Punkte“ Messpunkte bis zur
   Zielkraft entstehen. An jedem Punkt steht der Antrieb; nach „Beruhigen“ (Standard 0,5 s) wird 0,5 s gemittelt.
5. Entlasten mit denselben Schritten, zuletzt zurück zur Ausgangsposition.

Ergebnis: Kraft-Weg-Kurve (Be- und Entlastung), **Steifigkeit** in kg/mm (Ausgleichsgerade ab 20 % der
Spitzenkraft, mit R²), **Linearität** (größte Abweichung von der Geraden), **Hysterese** (Be- gegen Entlastung am
gleichen Weg) – beide in % der Spitzenkraft – und **Nullpunktrückkehr** in g. „CSV speichern“ lädt die Messpunkte
herunter, **„Für die Setzseite übernehmen“** speichert die Belastungskurve in diesem Browser für die
Nachgiebigkeitskorrektur (siehe [Auswertung](#auswertung-karte-auswertung)) und die Nachgiebigkeit (1 / Steigung der
Geraden) auf dem Pico als [Nachgiebigkeitsausgleich](#nachgiebigkeitsausgleich) beim Setzen (`mp compl`, `s`). Nach einer vollständigen Prüfung werden
Ergebnis und alle Messpunkte außerdem **auf dem Pico gespeichert** (`/steif.json`, die vorige Prüfung wird ersetzt):
KI-Agenten lesen sie über die MCP-Schnittstelle (Werkzeug `measurement_diagnosis`), unabhängig vom Browser. STOPP (oder
Esc) hält an, fährt die Zelle frei und setzt `fmax` zurück. Seite während der Prüfung nicht schließen.

**Sensorfehler:** Steht der Messwert am Anschlag des ADC (z. B. Aderbruch, fehlende Brückenspeisung) oder ändert er
sich 64 Werte lang überhaupt nicht (ADC oder SPI hängt), ist die Kraft unbekannt. Dann hält jede Abwärtsfahrt sofort
an („Sensorfehler“), und keine neue startet. Hochfahren mit `mot up <mm>` bleibt möglich. Im Protokoll steht
„SENSOR FAULT“ (Sensorfehler) und „Sensor plausible again“ (wieder plausibel), sobald die Messwerte 0,5 s lang in Ordnung sind. In der
Simulation wird nicht geprüft.

> **Kraftreserve:** Ein Nema-23-Motor an einer Spindel kann ein Vielfaches der 50 kg Nennlast drücken.
> Die Kraftgrenze im Pico ist schnell, aber Software. Einen fest verdrahteten Not-Aus, der die Motorversorgung
> bzw. ENA trennt, und einen mechanischen Anschlag vorsehen. Die ersten Fahrten mit kleiner Grenze
> (`mp fmax 2000`) machen.

### Parameter

| Name | Bedeutung | Standard |
|---|---|---|
| `spmm` | Schritte pro mm, 0 = gesperrt | 0 |
| `dir` | DIR-Pegel für „ab“ | 1 |
| `inv` | Ausgänge invertiert (Pin LOW = Optokoppler an; Steuerplatine: 0) | 0 |
| `ena` | 0 unbenutzt, 1 Opto an = Motor aus, 2 Opto an = Motor ein | 0 |
| `alm` | 0 aus, 1 Alarm bei LOW, 2 Alarm bei HIGH | 0 |
| `vsearch` | Geschwindigkeit Kontaktsuche und Überlauf (mm/s) | 1 |
| `vjog` | Geschwindigkeit Tippbetrieb und Rückfahrt beim Kalibrieren (mm/s) | 5 |
| `acc` | Beschleunigung (mm/s²) | 20 |
| `stroke` | maximaler Suchweg (mm, höchstens 45) | 45 |
| `over` | Schritte nach dem Kontakt | 10 |
| `calreturn` | Rückstellweg nach dem Kalibrieren: mm über dem Werkzeug-Endpunkt (höchstens `stroke`), 0 = zurück zur Startposition | 0 |
| `contact` | Laständerung, die als Kontakt gilt (g) | 100 |
| `fmax` | Maximalkraft, Abwärtsfahrt stoppt sofort (g, höchstens 50 000) | 50 000 |
| `compl` | Nachgiebigkeitsausgleich beim Setzen (µm/N, 0 = aus, höchstens 50), siehe [Nachgiebigkeitsausgleich](#nachgiebigkeitsausgleich) | 0 |
| `diestop` | 1 = setzen, bis der Anschlag der Matrize erkannt wird, 0 = bis zum berechneten Endpunkt; braucht `compl`, siehe [Setzen bis zum Anschlag](#setzen-bis-zum-anschlag) | 0 |
| `stopforce` | mit `diestop 1`: nach dem erkannten Anschlag um diese Kraft (g) nachdrücken; 0 = beim Erkennen halten (auch nach dem Update von älterer Firmware) | 9000 |

Die Schrittfrequenz liegt zwischen 16 Hz und 20 kHz. Ein Mikroschritt von 1600–3200 pro Umdrehung genügt beim
Closed-Loop-Treiber.

---

## Pressen

### Ablauf (Ansicht Setzen)

Die Setzkurve füllt links den Bildschirm, rechts stehen Ergebnis der letzten Patrone, Bereitschaft und START/STOPP;
Patronen-Tabelle und Details folgen darunter. Auswertung und Einstellungen sind eigene Ansichten (Navigation oben).

1. **Matrize einsetzen und tarieren.** Das Gewicht der Matrize wird abgezogen.
2. **Hub kalibrieren** (ohne Patrone): Der Motor fährt auf die Matrize, merkt sich den Endpunkt (Weg 0)
   und den tatsächlichen Endpunkt und fährt zurück.
3. **Los wählen oder anlegen** (Knopf „Los“ in der Kopfleiste oder „Los wählen …“: neues Los mit dem heutigen Datum als
   Namen anlegen oder eines der letzten öffnen). Jede Patrone wird sofort im aktiven Los gespeichert.
4. **Patrone einsetzen und START** (Knopf oder Taster): mit Anfahrgeschwindigkeit bis „Setzen ab“, dann mit
   Setzgeschwindigkeit bis zum kalibrierten Endpunkt (oder bis zur Maximalkraft), Haltezeit, mit
   Rückfahrgeschwindigkeit zurück zum Start. Ist eine Hülsennummer eingetragen, steht sie auf dem START-Knopf. Mit
   [Nachgiebigkeitsausgleich](#nachgiebigkeitsausgleich) liegt der Endpunkt um die Durchbiegung des Rahmens bei der
   Setzkraft tiefer.

Fehlt etwas, ist START gesperrt; der Grund steht unter dem Knopf, die offenen Punkte der Checkliste sind nicht
abgehakt. Bei der ersten Inbetriebnahme führt der [Einrichtungs-Assistent](#einrichtung) einmal durch alles.

### Diagramm und Kennwerte

Jede Pressung erscheint als Kurve **Kraft über Weg**; alle Pressungen der Sitzung liegen übereinander. Der Weg zählt
ab dem Werkzeug-Endpunkt: Das Werkstück berührt also bei einem negativen Weg. Ein Klick auf eine Kurve oder eine
Tabellenzeile zeigt ihre Kennwerte und die Abweichung zum Mittel der Sitzung.

**Achsen …** (über dem Diagramm) stellt für Weg und Kraft getrennt ein:

| Einstellung | Auto | Fest |
|---|---|---|
| Bereich | passt sich an die gezeigten Kurven an (wie bisher) | „von“ und „bis“, Weg in mm, Kraft in der gewählten Krafteinheit |
| Raster | Abstand der Gitterlinien automatisch (etwa 8 bzw. 5 Teilungen) | fester Abstand, z. B. 0,05 mm (eine Periode der Antriebswelligkeit) oder 5 N |

Bei festem Raster sind nur runde Werte beschriftet, die übrigen Linien blass; ein Raster, das für die
Diagrammbreite zu fein ist, wird automatisch vergröbert; der Dialog zeigt darunter, welcher Bereich und welches
Raster tatsächlich gezeichnet werden. Zahlen dürfen mit Komma oder Punkt eingegeben werden. Der feste Wegbereich gilt je Wegbezug (ab Kontakt /
ab Werkzeug-Endpunkt), beim Wechsel der Krafteinheit wird der Kraftbereich umgerechnet und das Kraftraster
springt auf Auto. Mausrad (zoomen) und Ziehen (verschieben) wirken weiterhin, Doppelklick kehrt zur Einstellung
zurück. Der Knopf ist hervorgehoben, solange etwas nicht auf Auto steht; der Browser merkt sich die Einstellung.

Status **abgeschlossen** heißt: Die Pressung lief ohne Abbruch bis zum Ende. Das ist **keine** Gut/Schlecht-Aussage
über das Teil – dafür Kennwerte, Rissverdacht und Trend prüfen.

- **Spitzenkraft** – Größte Kraft der Pressung und der Weg, bei dem sie auftrat.
- **Endkraft** – Mittel der letzten ca. 10 ms am Endpunkt; mit Haltezeit zusätzlich die Kraft am Ende der Haltezeit.
- **Kontakt, Presstiefe** – Kontakt: erster Messwert über der Kontaktschwelle (`mp contact`). Presstiefe: Weg vom
  Kontakt bis zum Endpunkt.
- **σ, Spannweite** – Standardabweichung und Max − Min aller Kraftwerte vom Kontakt bis zum Endpunkt. Die
  Sitzungsstatistik zeigt zusätzlich n, Mittel, Median, SD (σ), SD in %, MAD, Min, Max und ES (Spannweite) jedes
  Kennwerts über alle gültigen Pressungen – das Maß für die Gleichmäßigkeit.
- **Pressarbeit** – Fläche unter der Kurve ab Kontakt (Kraft × Weg) in Joule.

### Auflösung der Kurve

Die Kennwerte oben rechnet der Pico immer exakt aus **allen** Messwerten. Für die Kurve gibt es zwei Quellen:

| Quelle | Auflösung | Wo gespeichert |
|---|---|---|
| Pico-Kurve | höchstens 1984 Wegabschnitte über den Pressweg (Anfahrpunkt bis Endpunkt, höchstens 45 mm, Standard 5 mm), Kraft je Abschnitt gemittelt, 0,02 N Stufen. Beispiel: 5 mm Pressweg bei 320 Schritten/mm → 1 Schritt = 3,125 µm je Punkt. | Flash des Pico (immer) |
| Rohdaten | **jeder einzelne Messwert** mit Zeit (4 µs), Position (1 Motorschritt) und Kraft (1 Count ≈ 0,001 N), inklusive Haltezeit. Die Kurve hat einen Punkt je Motorschritt (z. B. 1/800 mm = 1,25 µm). | im Browser (IndexedDB) |

Feiner als ein Motorschritt geht es nicht, weil der Pico nur die ausgegebenen Schritte kennt (der Encoder bleibt im
Treiber). Die Kraft ist durch das Rauschen begrenzt (σ ≈ 0,066 N je Einzelwert bei 2000 SPS, 0,12 N bei 7500 SPS), nicht durch die
24 Bit des ADC.

#### Rohdaten im Browser

Solange die Hauptseite offen ist, holt der Browser während der Pressung alle 100 ms die neuen Messwerte vom Pico
(Puffer im Pico: 16384 Werte, also etwa 8 s bei 2000 SPS). Nach dem Speichern legt er sie unter Sitzung und
Pressnummer in der IndexedDB ab. Der Pico rechnet dafür nichts zusätzlich, die Kurve aus jedem Motorschritt, die
Auswertung und der Export laufen im Browser.

- Pressungen mit Rohdaten sind in der Tabelle mit **R** markiert. In den Details steht „Rohdaten CSV“: Zeit, Weg,
  Kraft und Phase jedes Messwerts.
- Rohdaten gibt es nur in dem Browser, der während der Pressung offen war. Fehlen sie (Seite zu, WLAN-Lücke länger
  als der Puffer), nutzt die Seite automatisch die Pico-Kurve.
- Die Hauptseite glättet beide Quellen für Anzeige und Auswertung mit einem gleitenden Mittel über **0,05 mm**
  Weg. Das ist genau eine Periode der Kraftwelligkeit des Antriebs (40 Schritte bei 800 Schritten/mm =
  1/100 Umdrehung der 5-mm-Spindel), die sich so herausmittelt. Sitzungsstatistik und Trend bleiben so
  vergleichbar, die Positionen (z. B. Weg der Fügekraft) werden mit Rohdaten genauer. Die Kennwerte des Pico
  (Fmax, Fmittel, …) und die Rohdaten-CSV bleiben ungeglättet.
- Browserdaten löschen entfernt auch die Rohdaten. Wichtige Pressungen als „Rohdaten CSV“ sichern.

### Auswertung (Karte „Auswertung“)

Berechnet im Browser aus den gespeicherten Kurven; Fenster und Schwellen sind einstellbar und gelten für alle
Pressungen. **Fügetiefe** = Weg vom Kontakt bis zum Endpunkt minus „Anschlag ausschließen“.

- **Weg ab Kontakt** – Kurven am Kontaktpunkt ausgerichtet: Unterschiede in Rohrlänge und Einlegehöhe verschwinden,
  man vergleicht das Material.
- **Fügekraft** – Größte Kraft bis vor den Anschlag – die Kraft der Verbindung, nicht des Werkzeugs.
- **Einführspitze** – Erstes lokales Maximum in den ersten 40 % der Fügetiefe (Fase, Aufweiten beginnt). Hinweis auf
  Fase, Grat und Durchmesser.
- **Plateau-Gerade** – Lineare Regression im Plateaufenster. **Steigung** (Kraft je mm) ≈ Reibwert ×
  Flächenpressung × Umfang; **Achsenabschnitt** = Grundkraft des Aufweitens; **Laufruhe** = Streuung um die Gerade
  (Ruckgleiten, beginnendes Kaltverschweißen). Dazu die Arbeit im Plateaufenster.
- **Kraftabfall, Rissverdacht** – Größter Kraftrückgang innerhalb der eingestellten Strecke im Fügebereich. Ab der
  Schwelle (Standard 5 % in 0,05 mm) wird die Pressung als Rissverdacht markiert – typisch für ein aufplatzendes
  dünnwandiges Rohr.
- **Wegfenster** – Kraft an festen Wegen ab Kontakt (Standard 1, 2, 3, 4 mm), Grundlage für spätere OK/NOK-Fenster.
- **Trend** – Ein Kennwert über die Pressnummer mit Mittel und ±3σ. Ein langsamer Anstieg der Plateaukraft oder der
  Laufruhe deutet auf Verschleiß oder nachlassende Schmierung.
- **Nachgiebigkeit abziehen** – Unter Last federn Rahmen, Spindel, Werkzeug und Wägezelle ein; der gemessene Weg
  enthält diese Durchbiegung (z. B. 0,9 mm bei 20 kg). Mit dem Haken zieht die Seite von jedem Kurvenpunkt die
  Durchbiegung bei seiner Kraft ab (Weg − d(F)), Kurven, Wege, Fügetiefe, Steigung und Plateauarbeit zeigen dann nur das
  Werkstück. d(F) kommt aus der Belastungskurve der [Steifigkeitsprüfung](#steifigkeit-prüfen) („Für die Setzseite
  übernehmen“ oder „Steifigkeits-CSV laden …“), ist also auch bei nicht linearer Steifigkeit richtig; über die
  gemessene Höchstkraft hinaus wird mit der Steigung des oberen Drittels verlängert – dafür besser bis zur höchsten
  Presskraft prüfen. Die Kurve bleibt im Browser (localStorage), Pico-Werte (Arbeit, `/batch/export`) bleiben
  unkorrigiert. Nach Umbauten an Rahmen oder Werkzeug neu messen.

„Auswertung als CSV“ exportiert alle Kennwerte und die Statistik in der gewählten Krafteinheit.
Die Krafteinheit (N, kg oder lbs) ist über dem Diagramm und unter Einstellungen › Darstellung wählbar; sie gilt auch für den CSV-Export.
Gespeichert wird immer in N.

### Wiederladen: Geschosse setzen

Beim Geschosssetzen ist die Kraft ein Maß für den **Halsdruck** (neck tension). Streut er, streut die
Mündungsgeschwindigkeit (v0) und damit die Höhenlage auf große Entfernung. Die Auswertung bietet dafür:

- **Mittlere Kraft im Plateau** – Mittelwert der Kraft im Plateaufenster (Standard 20–80 % der Fügetiefe): die Kraft
  im Hals ohne Einführen und ohne Kompression. Standard-Kennwert der Sortierung.
- **Einführspitze** – beim Setzen die Losbrechkraft. Sie steigt, wenn kalibrierte Hülsen lange liegen (Kohle,
  „Kaltverschweißen“ im Hals); ein Trend über die Sitzung zeigt das.
- **Kompression** – Steigt die Kraft nach dem Plateaufenster bis zum Ende um mehr als „Kompression ab“ (Standard 5 %)
  über die verlängerte Plateau-Gerade, gilt das als Kompression (gepresstes Pulver). Gezeigt werden **Beginn der
  Kompression** (Weg ab Kontakt) und **Kompressionskraft** (Kraft über der Geraden am Ende, 0 = keine). Das
  Plateaufenster muss vor der Kompression enden; sonst „Plateau bis“ verkleinern.
- **Kraftabbau beim Halten** – mit Haltezeit: wie viel Prozent der Endkraft während des Haltens nachlassen.
- **Nachgiebigkeit Rahmen** (Karte „Auswertung“, µm/N, 0 = aus) – Rahmen, Matrize und Wägezelle geben unter Last
  nach; der Antrieb fährt auf eine Position, das Werkzeug steht also um Nachgiebigkeit × Endkraft weniger tief.
  Messen: ohne Werkstück gegen einen starren Block pressen, Nachgiebigkeit = 1000 / Plateau-Steigung [N/mm]. Mit
  einem Wert ≠ 0 erscheinen **Durchbiegung am Ende** und **Presstiefe korrigiert**.

**Sortierung** (Karte neben der Verteilung): Kennwert wählen, Bezug **Median der Sitzung** (ab 3 gültigen
Pressungen) oder **fester Sollwert**, dazu die Grenzen für Klasse A und B in ± % vom Bezug. Jede gültige Pressung
bekommt **A**, **B** oder **Ausschuss** (außerhalb von B oder Rissverdacht). Das Ergebnis der letzten Pressung steht groß
im Ablauf unter der Live-Kraft, mit Abweichung in %, Losfortschritt („Los: 37 von 50“, Losgröße aus den Ladedaten) und
den Klassen-Zählern. Bei Ausschuss oder Abbruch piept der Browser (abschaltbar; erst nach einem Klick auf die Seite
erlaubt). Tabelle, Trend (gepunktete Grenzlinien, Farbe = Klasse) und das Histogramm **Verteilung** zeigen die
Klassen. Die Sitzungsstatistik nennt **Cpk** des Kennwerts gegen die Grenzen von Klasse B (ab 1,33 fällt kaum eine
Patrone aus Klasse B). Die Grenzen gelten für die ganze Sitzung und werden auf dem Pico gespeichert.

**Hülsennummern:** Unter START steht „Nächste Hülse Nr.“. Ist das Feld gefüllt, bekommt die nächste gültige Pressung
diese Nummer, danach wird hochgezählt (07 → 08, A12 → A13); Abbrüche verbrauchen keine Nummer. Leer = aus. Die
Nummer lässt sich in den Details der Pressung ändern. Die Zuordnung macht der Browser, der beim Pressen offen ist.

**Angaben je Patrone** (Details der Pressung, Gruppe „Patrone“): Hülse Nr., **v0**, **CBTO gemessen**, **Flieger**
(im Ziel abseits der Gruppe) und eine Bemerkung. v0 und CBTO stehen danach als Kennwerte in Statistik, Trend und
Vergleich.

**Ladedaten** (Karte unter „Verwaltung“): Kaliber, Geschoss und Los, Hülse und Los, Anzahl Brennungen, geglüht seit
dem letzten Schuss, Halsbuchse/Expanderdorn, Setzmatrize, CBTO Soll, Pulver, Ladung, Zündhütchen, Datum des
Kalibrierens, Losgröße, Bemerkung. Sie gehören zur aktiven Sitzung.

**Serien:** Kennwert der Sortierung (und v0) je N gültige Pressungen (Standard 10, z. B. 20 für einen Durchgang):
Mittel, SD, ES und Klassen je Serie.

**Chronograph importieren …** (Karte „Kennwert und Mündungsgeschwindigkeit“): CSV-Datei wählen oder Text einfügen
(Garmin Xero, LabRadar oder eine eigene Liste mit Komma, Semikolon oder Tabulator). Die Seite erkennt die Spalte mit
der Geschwindigkeit und die Einheit (m/s oder fps, änderbar) und ordnet die Schüsse **der Reihe nach** den gültigen
Pressungen ab der gewählten Nummer zu – also in der Reihenfolge schießen, in der gepresst wurde. Eine Zeile ohne
Geschwindigkeit überspringt eine Pressung. Gespeichert wird in m/s, angezeigt in der gewählten Einheit.

**Kennwert und Mündungsgeschwindigkeit:** Streudiagramm Kennwert ↔ v0 mit Ausgleichsgerade, **r**, **R²** und
Steigung (v0-Änderung je Krafteinheit), dazu die SD von v0 über alle Patronen, nur Klasse A und A+B. Wird die SD von
Klasse A deutlich kleiner als die von allen, lohnt das Sortieren; ist r nahe 0, hängt v0 bei diesem Los kaum von der
Setzkraft ab. Flieger sind rot umrandet.

**Sitzungen vergleichen** (Karte unter „Sitzungen“): eine zweite Sitzung laden, z. B. geglüht gegen nicht geglüht oder
zwei Halsbuchsen. Die Karte zeigt die mittleren Kurven beider Sitzungen (Band ±1 SD), je Kennwert Mittel ± SD, ES und n,
den Unterschied der Mittel, **p** des Welch-t-Tests (Mittelwerte), das SD-Verhältnis und **p** des F-Tests
(Streuung); p unter 0,05 ist hervorgehoben. Darunter die Ladedaten nebeneinander mit markierten Unterschieden.

**Speicherort:** Ladedaten, Sortierung, nächste Hülsennummer und die Angaben je Patrone liegen auf dem Pico in
`/s/<id>/zusatz.json` (höchstens 16 KB, reicht für einige Hundert Patronen mit allen Angaben). Der Browser speichert
Änderungen nach einer knappen Sekunde, nur im Stillstand; bis dahin steht „noch nicht gespeichert …“ im Kartenkopf.
Sie stehen im JSON-Export der Sitzung (`batch.extra`) und in „Auswertung als CSV“. Ändern zwei Browser gleichzeitig,
gilt der zuletzt gespeicherte Stand; ein anderer Browser sieht Änderungen nach dem Neuladen der Seite.

### Einstellungen

Gepresst und aufgezeichnet wird ab „Setzen ab“ über dem kalibrierten Werkzeug-Endpunkt, höchstens **45 mm**
(größter Hub, `PRESS_PATH_MAX_MM` in `src/config.h`); darüber fährt der Antrieb mit der Anfahrgeschwindigkeit.

`mp approach <mm>` (0–45, Standard 5): ab so vielen mm über dem Werkzeug-Endpunkt wird mit Pressgeschwindigkeit
gepresst; etwas höher als die Oberkante des Werkstücks wählen. Die 1984 Punkte der Pico-Kurve verteilen sich auf
diesen Weg: bei 5 mm etwa 2,5 µm, bei 10 mm 5,0 µm, bei 20 mm 10,1 µm, bei 45 mm 22,7 µm Abstand (aufgerundet auf
ganze Motorschritte) – so knapp wie möglich einstellen. Die Rohdaten im Browser haben unabhängig davon einen Punkt je Motorschritt; ein langer
Pressweg dauert aber entsprechend länger (bei 1 mm/s eine Sekunde je mm).
`mp vpress <mm/s>`: Pressgeschwindigkeit. `mp hold <ms>`: Haltezeit am Endpunkt.
`mp vapproach <mm/s>` (0,1–50, Standard 3): Anfahrt von der Startposition bis zum Anfahrpunkt.
`mp vreturn <mm/s>` (0,1–50, Standard 3): Rückfahrt nach dem Pressen. Danach `s`.

Unter Einstellungen stehen diese Werte in der Karte **Setzablauf**, in drei Gruppen:

| Gruppe | Felder (Befehl) |
|---|---|
| Weg | Setzen ab (`mp approach`), Rückstellweg nach Kalibrieren (`mp calreturn`) – beide in mm über dem Endpunkt; Nachgiebigkeitsausgleich (`mp compl`) in µm/N; Setzen bis zum Anschlag (`mp diestop`); Nachdrücken am Anschlag (`mp stopforce`) |
| Geschwindigkeit | Eilgang zur Patrone (`mp vapproach`), Setzgeschwindigkeit (`mp vpress`), Rückfahrt (`mp vreturn`) in mm/s |
| Kraft und Zeit | Kontakt ab (`mp contact`), Maximalkraft (`mp fmax`) in der gewählten Krafteinheit (der Pico rechnet in Gramm), Haltezeit (`mp hold`) in ms |

### Nachgiebigkeitsausgleich

Rahmen, Spindel, Wägezelle und Matrize federn unter der Setzkraft zurück: bei 2,6 µm/N und 250 N um 0,65 mm. Die
Hub-Kalibrierung findet den Endpunkt der Matrize bei kleiner Kraft; fährt die Presse auf dieselbe Motorposition,
bleibt eine Patrone mit hoher Setzkraft deshalb um (Kraft − Kraft beim Kalibrieren) × Nachgiebigkeit zu hoch, und die
Setztiefe folgt der Setzkraft. Mit `mp compl <µm/N>` (Feld „Nachgiebigkeitsausgleich“, setzt „Für die Setzseite
übernehmen“ der [Steifigkeitsprüfung](#steifigkeit-prüfen) automatisch) rechnet die Firmware den Endpunkt bei jedem
Messwert nach: Das Setzen endet, wo Motorposition − (Kraft − Kraft beim Kalibrieren) × Nachgiebigkeit den
kalibrierten Endpunkt erreicht, also an derselben wahren Lage des Presskopfs wie beim Kalibrieren. Steht der
Presskopf davor auf einem Anschlag der Matrize, steigt die Kraft so steil wie am Rahmen, und das Setzen endet mit
„Anschlag der Matrize“: ab 0,5 mm vor dem Endpunkt bei 70 % der Rahmensteifigkeit über 0,08 mm. Die Maximalkraft stoppt
weiterhin jede Fahrt. Die Kurve behält den Motorweg und endet mit Ausgleich deshalb hinter 0 (positiver Weg); „Nachgiebigkeit abziehen“
unter Einstellungen › Auswertung zeigt den wahren Weg. `over` (Überlauf der Kalibrierung) kann auf dem Standard von
10 Schritten bleiben. 0 = aus (Setzen bis zur kalibrierten Motorposition wie bisher).

### Setzen bis zum Anschlag

Bei einer Handmatrize, deren Kappe auf dem Matrizenkörper aufsitzt, legt die Matrize selbst die Setztiefe fest:
Weiterdrücken erhöht nur die Kraft. Für solche Matrizen „Setzen bis zum Anschlag“ einschalten (`mp diestop 1`, dann
`s`). Die Presse hält dann nicht am berechneten Endpunkt, sondern fährt weiter, bis der Anschlag erkannt wird, höchstens
0,5 mm über den Endpunkt hinaus. Dafür ist der Nachgiebigkeitsausgleich nötig (`mp compl`, Wert aus der
Steifigkeitsprüfung, typisch 2,6–3,0 µm/N); ohne ihn bleibt START gesperrt. Ein zu hoher Wert macht die Erkennung
empfindlicher und kann Fehlalarme auslösen.

Endet die Pressung ohne erkannten Anschlag (Reserveweg aufgebraucht oder Maximalkraft), wird die Patrone als
**„Nicht aufgesessen“** markiert und zählt nicht in der Statistik. Dann von Hand prüfen. Noch einmal pressen ist kein
Beweis: Das Geschoss sitzt schon fest, die Kraft steigt deshalb so steil wie am Anschlag.

Den Anschlag nur zu berühren reicht nicht, damit die Kappe fest aufsitzt. Nach dem Erkennen (etwa 20 N über der
Setzkraft) drückt die Presse deshalb um **„Nachdrücken am Anschlag“** weiter (`mp stopforce <g>`, Standard 9000 g ≈
88 N), hält und fährt zurück. Steigt die Kraft dabei nicht mehr steil, klemmte nur das Geschoss, und die Suche nach dem
Anschlag geht weiter. `fmax` muss über Setzkraft + 20 N + dieser Kraft liegen; kommt die Maximalkraft zuerst, steht das im
Protokoll. Die Auswertung lässt den steilen Anstieg am Anschlag von selbst weg, auch wenn er länger ist als „Anschlag
ausschließen“.

Für Matrizen ohne mechanischen Anschlag nicht verwenden: Das Geschoss säße dort bis zu 0,5 mm zu tief.

Geänderte Felder sind gelb markiert, Werte außerhalb des erlaubten Bereichs rot (dann ist „Übernehmen“ gesperrt).
„Übernehmen“ (oder Enter im Feld) sendet nur die geänderten Werte, „Verwerfen“ setzt sie auf die Werte des Pico
zurück. „Im Flash speichern“ übernimmt offene Änderungen und speichert dauerhaft (`s`). Liegt der Rückstellweg unter
„Setzen ab“, weist die Karte darauf hin.

### Simulation ohne Motor

`sim on` oder der Schalter unter Einstellungen › Simulation ([Entwicklermodus](#entwicklermodus)): Die Kraft wird aus der Position berechnet – virtuelles Werkzeug
unter der aktuellen Position, je Pressung ein Werkstück mit zufälliger Spitzenkraft. ADC und Zelle müssen
angeschlossen sein, `mp spmm` gesetzt. Danach Hub kalibrieren und pressen. Simulierte Pressungen sind markiert;
nach einem Neustart ist die Simulation aus. Solange sie läuft, steht oben auf der Hauptseite ein orangefarbener
Balken mit „Simulation beenden“ – in beiden Modi.

Der Knopf **„Parameter …“** neben dem Schalter öffnet das Simulationsfenster (oder `sim par` / `sim <name> <wert>`):

| Feld | Befehl | Standard | Bedeutung |
|---|---|---|---|
| Pressgeschwindigkeit | `mp vpress <mm/s>` | 1 | wie in den Pressparametern |
| Werkzeugabstand | `sim tool <mm>` | 15 | virtuelles Werkzeug so weit unter der Position beim Einschalten (= Hub bis zum Werkzeug); ändern setzt das Werkzeug neu, danach Hub kalibrieren |
| Fügeweg | `sim path <mm>` | 3 | Höhe des Werkstücks über dem Werkzeug (höchstens 45 mm, höchstens 98 % des Anfahrpunkts) |
| Spitzenkraft von / bis | `sim fmin <g>` / `sim fmax <g>` | 25 / 35 kg | zufällige Spitzenkraft je Pressung (im Fenster in kg) |
| Rauschen | `sim noise <g>` | 30 | Rauschen ± in Gramm |
| Rissquote | `sim crack <%>` | 8,3 | Anteil der Pressungen mit simuliertem Riss (Kraftabfall 15 %) |
| Einführspitze | `sim peak <%>` | 12 | Buckel an der Fase in % der Spitzenkraft, 0 = keine |

Der Pico hält die Werte nur bis zum Neustart. Der Browser merkt sich die zuletzt übernommenen Werte und schickt sie
beim Einschalten der Simulation wieder. Das Fenster zeigt auch, wie lange eine Pressung dauert und wie viele
Messwerte sie liefert.

### Sitzungen

Im Flash des Pico ist Platz für etwa 200 Pressungen. Sitzungen lassen sich als CSV (für Excel: Semikolon,
Dezimalkomma) oder JSON herunterladen. Danach alte Sitzungen löschen.

**Los sichern und zurückholen:** „Archiv“ in der Los-Liste lädt das Los als `batch_NNNN.wza` herunter – verlustfrei,
mit allen Kurven, Kennwerten, Ladedaten, Hülsen/v0/CBTO-Angaben und gelöschten Nummern. Danach das Los löschen, um
Platz zu schaffen. **Los-Archiv importieren …** spielt die Datei wieder ein (auch auf einem anderen Pico); das Los
bekommt seine alte Nummer, wenn sie frei ist, sonst die nächste freie, und das aktive Los bleibt aktiv. Der Import
geht nur im Stillstand und prüft vorher den freien Speicher; ist die Datei beschädigt oder bricht die Verbindung ab,
wird nichts Halbes gespeichert. Die Rohdaten je Motorschritt liegen nur im Browser (IndexedDB) und sind nicht im
Archiv – nach dem Import zeigt die Auswertung die Pico-Kurve.

**Zusatzdaten vom Schießstand:** **Zusatzdaten importieren …** liest die Datei `batch_NNNN_extra.json` des
Smartphone-Begleiters (siehe unten) und übernimmt v0, Flieger, Bemerkungen,
Hülsennummern und Ladedaten in ihr Los – gefunden über die Erstellzeit, auch wenn das Los durch einen Archiv-Import
eine neue Nummer bekommen hat. Übernommen wird nur, was im Begleiter geändert wurde; was inzwischen auf dem Pico
eingetragen wurde, bleibt. Wurde ein Feld auf beiden Seiten verschieden geändert, listet der Dialog es auf und man
wählt, ob die Datei oder der Pico gewinnt.

**Begleiter auf dem Smartphone (Schießstand):** `https://eggce.github.io/OpenSmartPress/` auf dem Handy öffnen
(Android: „App installieren“; iPhone: Teilen → „Zum Home-Bildschirm“) – danach läuft er ohne Netz. Zu Hause auf
dem Handy in der Los-Liste „Archiv“ antippen und das `.wza` im Begleiter mit **Los öffnen …** laden. Am
Schießstand öffnet der Begleiter die Ansicht **Schießstand**: eine Patrone nach der anderen mit Klasse und Kurve;
v0 eintippen und Enter speichert und springt zur nächsten Patrone, **Flieger** markiert einen Schuss abseits der
Gruppe, dazu eine Bemerkung. Die Reihenfolge folgt Patronen-Nr., Hülsen-Nr. oder Klasse (A zuerst), wahlweise nur
Patronen ohne v0. Darunter: Geschwindigkeit je Klasse (lohnt das Sortieren?), Standdaten (Datum, Ort, Waffe,
Entfernung, Temperatur, Luftdruck, Wind) und Gruppen (Patronen z. B. `1-5`, Streukreis in mm → MOA, v0-Streuung und
Klassen der Gruppe). Der Chronograph-Import geht dort ebenfalls; Kurven, Sortierung und Statistik funktionieren wie
auf dem Pico. Wieder zu Hause: **Zusatzdaten exportieren**
(Teilen-Menü oder Download), dann auf der Pressseite **Zusatzdaten importieren …**. Wird dasselbe Los später erneut
geöffnet (z. B. mit weiteren Patronen), bleiben die Eingaben aus dem Begleiter erhalten. Einzelheiten:
`companion/README.de.md`.

**Einzelne Pressung löschen:** Pressung auswählen, in den Details unter „Verwaltung“ auf
„Patrone löschen“ klicken und bestätigen (oder `batch delpress <Nr> yes` für die aktive Sitzung). Die Pressung fehlt danach
in Diagramm, Tabelle, Statistik, Trend und Export, ihre Rohdaten im Browser werden entfernt und ihr Flash-Block
wird frei. Die Nummer bleibt belegt (die nächste Pressung bekommt nicht dieselbe Nummer), damit Nummern in
exportierten Dateien eindeutig bleiben. Löschen geht nur im Stillstand und lässt sich nicht rückgängig machen.

> Die Kraftgrenze stoppt den Motor schnell, ersetzt aber keine Schutzeinrichtung (Not-Aus, Schutzhaube,
> Zweihandbedienung).

---

## Befehle

Eingabe im Feld unter dem Protokoll oder im seriellen Monitor (Zeilenende „Neue Zeile“). Dezimalkomma geht auch.
Die deutschen Befehle früherer Firmware gelten nicht mehr, siehe [Glossar](docs/glossary.md#commands-of-earlier-firmware).

| Befehl | Funktion |
|---|---|
| `t [n]` | Tara aus n Werten (Standard etwa 2 s) |
| `k <g> [n]` | Kalibrieren mit bekanntem Gewicht in Gramm |
| `f <c/g>` | Faktor direkt setzen (Counts pro Gramm) |
| `r <sps>` | Datenrate (Stufe, mit 8-MHz-Quarz × 1,0417, siehe [Quarz](#quarz-und-tatsächliche-rate)): 2.5 5 10 15 25 30 50 60 100 500 1000 2000 3750 7500 15000 30000 |
| `fl <s>` | Glättung in Sekunden (0–60, `fl 0` bzw. `fl off` = keine) |
| `ws <s>` | Dauer der Live-Statistik (0,5–60 s) |
| `n [n]` | Rauschanalyse über n Werte (Standard etwa 5 s) |
| `nv [s] [sps …]` | Rauschvergleich mehrerer Datenraten, je s Sekunden |
| `s` | Einstellungen dauerhaft speichern |
| `i` | Status anzeigen |
| `m <0..4>` | USB-Ausgabe: 0 aus, 1 lesbar, 2 CSV, 3 Plotter, 4 binär |
| `cfg` | `#CFG`-Zeile (Umrechnungsgrößen) senden |
| `mot` | Antrieb: Status, Position, letzte Kalibrierung |
| `mot cal` | Hub kalibrieren (Endpunkt-Kalibrierung, nach jedem Einschalten) |
| `mot down\|up <mm>` | Tippbetrieb; `mot s <n>` = n Schritte (+ ab) |
| `mot zero\|on\|off` | Position 0 setzen, Motorstrom ein bzw. aus |
| `mot stop` | Anhalten (auch `x`, Esc im Browser, STOPP-Taster) |
| `mp [name wert]` | Antrieb- und Press-Parameter anzeigen bzw. setzen (u. a. `approach`, `vpress`, `hold`) |
| `setup` | Stand der Einrichtung; `setup drive ok` = Antrieb geprüft (nötig für `mot cal` und Setzen), `setup done` = abschließen, `setup reset` = zurücksetzen (danach `s`) |
| `press` / `press x` | Pressung starten (wie START-Taster) / abbrechen |
| `sim [on\|off]` | Simulation ohne Motor (Kraft aus der Position berechnet) |
| `sim par` / `sim <name> <wert>` | Simulationsparameter anzeigen / setzen: `tool path fmin fmax noise crack peak` |
| `batch` | Sitzungen anzeigen; `batch new <Name>`, `batch select <Nr>`, `batch close`, `batch delete <Nr> yes` |
| `batch delpress <Nr> yes` | Pressung `<Nr>` der aktiven Sitzung löschen (Nummer wird nicht neu vergeben) |
| `enc` | Encoder-Test: zählt EA/EB an GP10/GP11 mit. Welle von Hand genau 1 Umdrehung drehen: Zählschritte = 4 × Strichzahl. Bei `mot s <n>` zeigt „counts/motor step“, ob Encoder und Treibereinstellung zusammenpassen. `enc 0` = Zähler null, `enc off` = beenden |
| `wifi [on\|off]` | WLAN-Status bzw. ein-/ausschalten (wieder an nur über USB) |
| `wifi ssid <SSID>`, `wifi pw <Passwort>`, `wifi name <name>`, `wifi ok` | WLAN-Zugangsdaten über USB setzen: vorbereiten, dann mit `wifi ok` speichern und verbinden (Groß-/Kleinschreibung zählt) |
| `wifi hotspot [off]` | Einrichtungs-Hotspot öffnen bzw. schließen |
| `wifi forget yes` | WLAN-Zugangsdaten löschen, Hotspot öffnen |
| `wd` | Watchdog-Status, Grund des letzten Neustarts und höchste Stapelbelegung beider Kerne (`wd test 0\|1` hängt einen Kern zum Test auf und löst einen Neustart aus) |
| `c` | Selbstkalibrierung des ADC (Offset und Verstärkung) |
| `d` | Register des ADS1256 anzeigen |
| `init` | ADS1256 neu starten |
| `x` | Antrieb anhalten bzw. laufenden Auftrag abbrechen |
| `w yes` | Werkseinstellungen (löscht Tara und Kalibrierung) |
| `h` | Hilfe im Protokoll |
