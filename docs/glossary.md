# Glossary

The code, commands and documentation use these English terms. The German column helps when reading older commits,
the German UI or files written by earlier firmware.

| English | Meaning | German |
|---|---|---|
| batch | cartridges pressed under one set of settings, stored in one folder | Sitzung, Los |
| lot | manufacturer lot of bullets or cases (never a batch) | Charge |
| press | one pressing operation with its curve and statistics | Pressung |
| seating | pressing a bullet into a case | Setzen |
| die | the tool that forms the stop; "tool" in the code | Matrize, Werkzeug |
| die stop | the press head sits on the die before the target is reached | Anschlag |
| drive | stepper motor with its driver and motion control | Antrieb |
| stroke | usable travel of the drive | Hub |
| approach / return | rapid move before / after pressing | Anfahrt / Rückfahrt |
| contact | first touch of the tool during calibration | Kontakt |
| overtravel | movement beyond the contact during calibration | Überlauf |
| endpoint | calibrated end position of a press | Endpunkt |
| compliance | elastic deflection of the frame per newton (µm/N) | Nachgiebigkeit |
| stiffness | inverse of compliance | Steifigkeit |
| load / force | measured value in counts / in newtons or grams | Last / Kraft |
| tare | zero point of the scale | Tara |
| factor | calibration factor in counts per gram | Faktor |
| sample | one ADC value, or one recorded point of a press | Messwert, Probe |
| job | non-blocking measurement over many samples (tare, noise, ...) | Auftrag |
| rate name | data rate as named in the ADS1256 datasheet at 7.68 MHz | Stufe |
| extra data | load data, sorting and per-press values of the press page | Zusatzdaten |
| companion | smartphone app for the range | Begleiter |

## Commands of earlier firmware

The German commands no longer work. Single letters (`h i t k f r m n d c s w x`), `fl`, `nv`, `ws`, `wd`, `cfg`, `init`,
`enc`, `mot`, `mp` and `sim` keep their names.

| Old | New |
|---|---|
| `hilfe`, `tara`, `kal`, `faktor`, `modus`, `rausch`, `rauschvergleich`, `speichern` | `help`, `tare`, `cal`, `factor`, `mode`, `noise`, `noisecmp`, `save` |
| `w ja`, `werk ja` | `w yes`, `factory yes` |
| `m aus`, `m lesbar`, `fl aus`, `enc aus` | `m off`, `m readable`, `fl off`, `enc off` |
| `mot kal`, `ab`, `auf`, `null`, `ein`, `aus` | `mot cal`, `down`, `up`, `zero`, `on`, `off` |
| `mp vsuch`, `vfahrt`, `hub`, `ueber`, `kontakt`, `kalrueck` | `mp vsearch`, `vjog`, `stroke`, `over`, `contact`, `calreturn` |
| `mp anfahrt`, `halt`, `vanfahrt`, `vrueck`, `nachg` | `mp approach`, `hold`, `vapproach`, `vreturn`, `compl` |
| `pr` | `press` |
| `sim an`, `aus` | `sim on`, `off` |
| `sim werkzeug`, `weg`, `rauschen`, `riss`, `spitze` | `sim tool`, `path`, `noise`, `crack`, `peak` |
| `sit neu`, `wahl`, `zu`, `loeschen <no> ja`, `pl <no> ja` | `batch new`, `select`, `close`, `delete <no> yes`, `delpress <no> yes` |
| `einr`, `einr antrieb ok`, `einr fertig`, `einr neu` | `setup`, `setup drive ok`, `setup done`, `setup reset` |
| `wlan an`, `aus`, `netz`, `hotspot aus`, `vergessen ja` | `wifi on`, `off`, `ssid`, `hotspot off`, `forget yes` |
