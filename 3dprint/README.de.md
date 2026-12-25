# Pressenrahmen aus dem 3D-Drucker

[English](README.md) · **Deutsch**

![Gedruckter Rahmen aus sechs Richtungen, mit Linearmodul (blau)](rahmen-druck-vorschau.png)

Einteiliger Rahmen für OpenSmartPress. Er trägt das Linearmodul mit dem Motor, die Wägezelle und auf der Rückseite
die Gehäuse der Elektronik.

## Dateien

| Datei | Inhalt |
|---|---|
| `rahmen-druck.stl` | Rahmen, fertig zum Drucken ausgerichtet (stehend, Unterseite auf dem Bett) |
| `rahmen-druck-Teller.stl` | Teller auf der Wägezelle, Ø 40 × 5 mm (in Einbaulage: im Slicer flach hinlegen) |
| `rahmen-druck-Pressstempel.stl` | Pressstempel am Linearmodul (in Einbaulage: im Slicer ausrichten) |
| `rahmen-druck.step` | Rahmen zum Weiterbearbeiten in jedem CAD-Programm |
| `rahmen-druck.FCStd` | FreeCAD: Rahmen mit Linearmodul, Wägezelle, Teller und Pressstempel |
| `rahmen_druck.py` | Erzeugt den Rahmen; alle Maße stehen oben in der Datei |
| `frame-alu.FCStd` | Alu-Entwurf, auf dem der Druckrahmen beruht; das Skript liest daraus die Einbauteile |

Die Gehäuse der Elektronik sind noch nicht enthalten.

## Drucken

- **Druckraum:** 150 × 140 × 202 mm, stehend, ohne Stützen.
- **Material:** PLA ist am steifsten, solange der Rahmen unter etwa 45 °C bleibt. PETG hält mehr Wärme aus, biegt sich
  aber etwa 1,7-mal so stark.
- **Einstellungen für den Rahmen:** 0,2 mm Schichthöhe, 6 Wandlinien (≥ 2,7 mm), 6 obere und untere Schichten, 40 %
  Gyroid-Füllung; etwa 1,3 kg PLA.

## Zusammenbau

| Verbindung | Teile |
|---|---|
| Linearmodul (Lochbild 60 × 85 mm) | 4 × M6 durch den 25 mm dicken Rücken, große Scheiben (DIN 9021) auf der Rückseite |
| Wägezelle (Tasche Ø 25,3 mm) | 3 × M3 × 16 Senkkopf (ISO 10642) von unten, Lochkreis 20 mm |
| Gehäuse auf der Rückseite | 8 × M3-Gewindeeinsatz (Loch Ø 4 mm, 7 mm tief) |

1. Die M6-Schrauben nach einem Tag nachziehen, weil sich der Kunststoff setzt.
2. Das Kabel der Wägezelle tritt seitlich aus der Basis aus. Es braucht eine Zugentlastung.
3. Nach dem Zusammenbau die [Steifigkeitsprüfung](../README.de.md#steifigkeitsprüfung-bis-20-kg) ausführen.

## Steifigkeit

Berechnet (Finite Elemente, PLA, 40 % Füllung, 500 N auf der Wägezelle): Die Auflage der Wägezelle senkt sich um
0,08 mm bei festen und um 0,12 mm bei losen M6-Schrauben. Der Alu-Entwurf, mit denselben Einstellungen gedruckt,
kommt auf 0,17 mm und 0,32 mm. Das sind keine Messwerte.

## Rahmen neu erzeugen

Mit FreeCAD (getestet mit 26.3), aus dem Projektordner:

```
"C:/Program Files/FreeCAD 26.3/bin/freecadcmd.exe" 3dprint/rahmen_druck.py
```

Das überschreibt `rahmen-druck.stl`, `.step` und `.FCStd`. Das Skript prüft auch auf Kollisionen mit den Einbauteilen.

## Lizenz

[CC BY-NC-SA 4.0](../LICENSE), wie das gesamte Projekt.
