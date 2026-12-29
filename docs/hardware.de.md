# Hardware – Datenblätter und Kennwerte

[English](hardware.md) · **Deutsch**

Inhalt: Mikrocontroller (Pico 2 W), Wägezelle, Antrieb (Treiber HB808C), Linearmodul mit Kugelumlaufspindel.

Technische Daten der verbauten Teile als Referenz (auch als Kontext für KI-Assistenten). Verdrahtung, Pins und
Bedienung stehen in `README.de.md`, die Grenzwerte im Code in `src/config.h`.

## Mikrocontroller: Raspberry Pi Pico 2 W (RP2350)

| Kenngröße | Wert |
|---|---|
| Prozessor | RP2350A, 2 × Arm Cortex-M33, 150 MHz (Firmware nur mit ARM, nicht RISC-V) |
| Rechenwerk | Divisionsbefehl in Hardware, FPU für `float` (einfache Genauigkeit); `double` und 64-Bit-Division in Software |
| RAM | 520 KB SRAM |
| Flash | 4 MB QSPI; aufgeteilt in 2 MB Programm und 2 MB Dateisystem (Sitzungen, Einstellungen) |
| WLAN | Infineon CYW43439, nur 2,4 GHz (wie Pico W) |
| GPIO | 3,3-V-Logik, Treiberstärke Standard 4 mA, einstellbar bis 12 mA |
| Watchdog | max. ca. 16,7 s (Firmware: 8 s) |
| Pinbelegung | gleich wie Pico W (GP23/24/25/29 intern für den WLAN-Chip) |

Folgen für die Firmware:

- **Erratum RP2350-E9 (Stepping A2):** Ein GPIO-Eingang mit eingeschaltetem internem Pull-down kann nach einem
  HIGH-Pegel bei etwa 2 V hängen bleiben (Leckstrom des Eingangs ist größer als der Pull-down-Strom). Abhilfe laut
  Datenblatt: externer Pull-down ≤ 8,2 kΩ oder den Eingang nicht mit Pull-down betreiben. Die Firmware benutzt
  daher keine internen Pull-downs: die Encoder-Eingänge (`enc`, GP10/GP11) ziehen über den 20-kΩ-Widerstand des
  Teilers nach GND (zusammen mit dem 10-kΩ-Widerstand an einem LOW treibenden Encoder ≈ 6,7 kΩ). Taster und ALM
  benutzen Pull-ups (nicht betroffen), DRDY und MISO werden vom ADS1256 getrieben. Das Stepping zeigt `i`
  („Prozessor: RP2350 A2“); ob neuere Steppings betroffen sind, steht in der Errata-Liste des Datenblatts.
- Code, der aus Interrupts läuft, muss im RAM liegen. `gpio_get()` verzweigt auf dem RP2350 (48 GPIOs) und wird
  nicht mehr eingebettet; im DRDY-Interrupt wird der Pin deshalb direkt aus `sio_hw->gpio_in` gelesen.
  `tools/ram_pruefen.py` prüft das nach jedem Übersetzen (auch in der CI).
- Taktteiler: PWM-Takt 150 MHz / 150 = 1 MHz (ganzzahlig), SPI-Takt für den ADS1256 1,875 MHz (≤ fCLKIN/4: 1,92 MHz beim 7,68-MHz-Modul, 2 MHz beim 8-MHz-Quarz der Steuerplatine).

## Wägezelle

Vollbrücke 350 Ω, legierter Stahl. Angaben laut Datenblatt des Händlers (Baureihe, „Messbereich 0–2 T“ steht dort für
die ganze Baureihe; verbaut ist die **50-kg-Variante**, `RATED_LOAD_G = 50000` in `src/config.h`).

| Parameter | Wert |
|---|---|
| Messbereich (Baureihe) | 0–2 t, verbaut: 50 kg |
| Ausgangsempfindlichkeit (Kennwert) | 1,0–2,0 ± 0,05 mV/V |
| Nullpunkt (Ausgang ohne Last) | ± 1 % F.S. |
| Nichtlinearität | 0,5 % F.S. |
| Hysterese | 0,3 % F.S. |
| Wiederholbarkeit | 0,3 % F.S. |
| Kriechen (30 min) | 0,1 % F.S. |
| Temperatureinfluss auf Ausgang (Spanne) | 0,1 % F.S. / 10 °C |
| Temperatureinfluss auf Nullpunkt | 0,1 % F.S. / 10 °C |
| Antwortfrequenz | 10 kHz |
| Material | legierter Stahl |
| Impedanz | 350 Ω |
| Isolationswiderstand | ≥ 5000 MΩ / 100 V DC |
| Speisespannung | 5–10 V (im Datenblatt fälschlich „Betriebstemperaturbereich“) |
| Betriebstemperatur | −20 … 80 °C |
| Sichere Überlast | 120 % F.S. |
| Maximale (Bruch-)Überlast | 150 % F.S. |
| Kabel | Ø 3 mm, 2 m |
| Zugfestigkeit des Kabels | 10 kg |

Adernfarben: Rot = +Speisung, Schwarz = GND, Grün = Signal + (AIN0), Weiß = Signal − (AIN1).

### Was daraus für diesen Aufbau folgt (50 kg, 5,00 V Speisung)

| Größe | Wert bei 50 kg F.S. |
|---|---|
| Signal bei Nennlast | 5–10 mV (1,0–2,0 mV/V × 5 V), typisch ~7,5 mV → Startfaktor `DEFAULT_FACTOR` ≈ 16,1 Counts/g |
| Nullpunkt ohne Last | bis ± 500 g bzw. ± 50–100 µV → wird per Tara entfernt, weit innerhalb ± 78 mV (PGA 64) |
| Nichtlinearität | ± 250 g – mit einem Faktor (Einpunkt-Kalibrierung) nicht korrigierbar; Kalibriergewicht nahe am Arbeitsbereich wählen |
| Hysterese / Wiederholbarkeit | je ± 150 g – Untergrenze für die Aussagekraft einzelner Pressungen, unabhängig vom ADC-Rauschen |
| Kriechen | ± 50 g in 30 min unter konstanter Last |
| Temperatur | ± 50 g / 10 °C auf Nullpunkt und Spanne – nach Temperaturwechsel neu tarieren |
| Sichere Überlast | 60 kg = `ALARMGRENZE_G` (120 %) |
| Bruchlast | 75 kg (150 %) – mechanische Grenze, die Motorkraft muss sicher darunter bleiben |

Hinweise:

- Die Datenblattgenauigkeit (0,3–0,5 % F.S.) ist deutlich gröber als die ADC-Auflösung (≈ 0,06 g/Count).
  Rauschwerte im Bereich weniger Gramm sind erreichbar, absolute Kraftwerte sind aber nur auf ca. ± 0,5 % F.S.
  genau – Kraftgrenzen und Statistiken entsprechend bewerten.
- Speisung 5 V liegt am unteren Ende des zulässigen Bereichs (5–10 V); höhere Speisung gäbe mehr Signal, ist aber
  durch den LT3042-Aufbau und den ADS1256-Eingangsbereich (5-V-Versorgung, Puffer an) festgelegt.
- Die Antwortfrequenz (10 kHz) begrenzt die Messdynamik nicht: Die Datenrate des ADS1256 bei den verwendeten
  Raten liegt im selben Bereich bzw. darunter, die mechanische Anordnung (Werkzeug, Spindel) ist langsamer.
- Kabel nicht als Zugentlastung belasten (max. 10 kg).

## Antrieb: Treiber HB808C (Nema 23, Closed Loop)

Angaben laut Händlerbeschreibung.

| Parameter | Wert |
|---|---|
| Typ | DSP-Schrittmotortreiber mit geschlossenem Regelkreis (Encoder-Rückführung) |
| Max. Spitzenstrom | 13 A |
| Impulsantwortfrequenz | 200 kHz (max. Schrittfrequenz an PUL) |
| Mikroschritt | 200–25 600 Impulse/Umdrehung (ppr) |
| Eingangsspannung | 24–80 V DC |
| Schutzfunktionen | Überspannung, Überstrom, Verfolgungsfehler (Positionsabweichung), Überlast → Alarmausgang ALM |
| Signaleingang | PUL/DIR oder CW/CCW (umschaltbar), differenziell |
| Signalpegel | 4,5–28 V, kein Vorwiderstand nötig – 3,3 V vom Pico reichen **nicht**; die Steuerplatine schaltet PUL−/DIR−/ENA− mit AO3400A-MOSFETs gegen GND (gemeinsame Anode an 5 V, siehe `README.de.md`) |

Folgen für die Firmware:

- Auf der Steuerplatine treiben die Pico-Pins nur die MOSFET-Gates (100 Ω in Reihe, 100 kΩ Pull-down), der Strom
  der Optokoppler (ca. 7–16 mA) fließt von 5 V über den MOSFET nach GND. Ohne Pico (Reset, nicht gesteckt) bleiben
  die Gates low: Optokoppler aus. Die Firmware stellt GP2/GP3/GP4 in `antrieb::init()` weiterhin auf 12 mA
  Treiberstärke (nötig beim alten Testaufbau mit MOSFET-Pegelwandler, wo der LED-Strom in den Pin floss; auf der
  Platine unschädlich).
- `schritteProMm` (`mp spmm`) = am Treiber eingestellte ppr / Spindelsteigung, z. B. 1600 ppr / 5 mm = 320 Schritte/mm
  (eingestellt sind 4000 ppr → 800 Schritte/mm, siehe unten).
- Schrittfrequenz = Geschwindigkeit × `schritteProMm`; muss unter 200 kHz bleiben (bei 800 Schritten/mm und
  100 mm/s: 80 kHz).
- Bei Verfolgungsfehler/Überlast (z. B. Werkzeug blockiert, Kraft zu groß) geht der Treiber auf Alarm und der Motor
  wird stromlos → ALM an GP5 auswerten (`mp alm`), danach ist die Position nicht mehr gesichert (neu kalibrieren).
- Das Datenblatt nennt kein Drehmoment des Motors; die Presskraft wird deshalb nur über die Wägezelle begrenzt.

### Anschluss und Einstellung (am Aufbau geprüft)

**Encoder-Kabel des Motors** an der 6-poligen Encoder-Klemme des HB808C. Die Farben weichen von den üblichen Tabellen
ab (dort ist z. B. Orange bzw. Weiß = GND) – bei diesem Motor ist **Schwarz = GND**:

| Klemme | Signal | Ader |
|---|---|---|
| 1 | EB+ | gelb |
| 2 | EB− | orange |
| 3 | EA+ | grün |
| 4 | EA− | blau |
| 5 | VCC (+5 V vom Treiber) | rot |
| 6 | EGND | schwarz |

Fehlerbild bei falschem GND/vertauschten Paaren: Der Motor hält im Stillstand und federt zurück, brummt aber laut,
sobald er fahren soll, und der Treiber geht auf Schleppfehler (rote LED). Prüfen lässt sich die Belegung ohne Strom
mit der Diodenprüfung (rote Spitze auf GND → jede Signalader ca. 0,6 V, umgekehrt OL) und mit Strom an den Pegeln
(LOW < 0,5 V, HIGH ca. 4–5 V, die beiden Adern eines Paars immer entgegengesetzt). Der Prüfbefehl `enc` und der
Sketch `tools/motortest/` zählen den Encoder zusätzlich am Pico mit.

**DIP-Schalter** (Handbuch: SW1–4 Mikroschritt, SW5 Drehrichtung, SW6 Regelmodus, SW7/8 Motortyp; die Tabelle des
Händlers beschriftet die Mikroschritt-Spalten fälschlich mit SW5–SW8): SW1–4 = ON OFF ON OFF → **4000 Impulse/U**,
also `mp spmm 800` bei 5 mm Steigung; SW5 OFF (CCW), SW6 OFF (FOC), SW7/8 = OFF/ON (57er-Closed-Loop-Motor).

**Fehlercodes** der roten LED (blinkt im 5-s-Zyklus; Rücksetzen nur durch Aus-/Einschalten): 1× Überstrom,
2× Überspannung (> 90 V), 5× Schleppfehler außerhalb der Toleranz. Unterspannungsabschaltung unter 15 V.

**Steuereingänge:** gemeinsame Anode (PUL+/DIR+/ENA+ an 5 V, die MOSFETs der Platine ziehen PUL−/DIR−/ENA− bei
High-Pegel am Pin nach GND) mit `mp inv 0` (der Pegelwandler des alten Testaufbaus zog sie bei Low-Pegel nach GND:
`mp inv 1`); ENA offen = freigegeben. Impuls ≥ 1,5 µs, DIR ≥ 1 µs vor der Flanke (Firmware: 5 µs bzw. 20 µs).
Eingangsstrom 6–16 mA. Versorgung 24–80 V, empfohlen 36/48 V.

Im selben Angebot gibt es eine Open-Loop-Variante mit Treiber **DM556** (20–50 V DC, 400–25 600 Schritte/U) – sie ist
**nicht** verbaut.

## Linearmodul mit Kugelumlaufspindel

Angaben laut Händlerbeschreibung (Modell GGP5080, Baureihe mit Nema-17/23-Halterung).

| Parameter | Wert |
|---|---|
| Spindel | SFU1605 (Ø 16 mm, Steigung 5 mm); Baureihe auch mit SFU1204 / SFU1610 – **verbaute Variante prüfen** (Annahme: SFU1605) |
| Genauigkeitsklasse | C7 |
| Wiederholgenauigkeit | 0,02–0,05 mm |
| Wirkhub | 50–300 mm wählbar (Firmware: `hubMm` ≤ 45 mm) |
| Gesamtlänge | Wirkhub + 120 mm |
| Schlitten | 50 × 80 mm |
| Führung | 2 × Rundstange Ø 12 mm |
| Max. Last horizontal | 40 kg |
| Max. Last vertikal | 20 kg |
| Max. Geschwindigkeit | 100 mm/s |
| Material | Aluminium („Flugzeugaluminium“) |

Folgen für diesen Aufbau:

- **Kraftbegrenzung:** Das Modul ist vertikal nur für 20 kg Nutzlast angegeben, die Wägezelle und die Firmware
  erlauben bis 50 kg (`RATED_LOAD_G`, `maxKraftG`). Die Angabe bezieht sich auf die bewegte Last (Führung/Lager); die
  Spindel selbst (SFU1605, dyn. Tragzahl im kN-Bereich) hält deutlich mehr, aber Führung, Halterung und
  Motorkupplung sind die Schwachstellen. Bei Pressungen über ~20 kg Verformung und Spiel beobachten; `mp fmax`
  nicht unnötig hoch setzen.
- **Weg-Auflösung:** Bei 5 mm Steigung und 4000 ppr (800 Schritte/mm) ist ein Schritt 1,25 µm, weit feiner als die
  Wiederholgenauigkeit (20–50 µm) – Wegangaben in den Presskurven sind auf etwa ± 0,05 mm genau, dazu kommt die
  elastische Verformung von Rahmen und Wägezelle unter Last.
- **Geschwindigkeit:** Eilgang (`vapproach`, `vreturn`, `vjog`) und `vpress` höchstens 100 mm/s.
- Kugelgewindespindeln sind nicht selbsthemmend: Ohne Motorstrom (ENA aus, Not-Aus, Treiberalarm) kann der
  Schlitten bei vertikalem Einbau durch Eigengewicht oder Restkraft nach unten laufen.
