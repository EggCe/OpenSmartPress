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
