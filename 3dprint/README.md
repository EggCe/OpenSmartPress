# 3D-printed press frame

**English** · [Deutsch](README.de.md)

![Printed frame from six directions, with the linear module (blue)](rahmen-druck-vorschau.png)

One-piece frame for OpenSmartPress. It carries the linear module with the motor, the load cell and, on the back, the
housings for the electronics.

## Files

| File | Content |
|---|---|
| `rahmen-druck.stl` | Frame, already oriented for printing (upright, underside on the bed) |
| `rahmen-druck-Teller.stl` | Plate on the load cell, Ø 40 × 5 mm (in installed position: lay it flat in the slicer) |
| `rahmen-druck-Pressstempel.stl` | Press ram on the linear module (in installed position: orient it in the slicer) |
| `rahmen-druck.step` | Frame for further editing in any CAD program |
| `rahmen-druck.FCStd` | FreeCAD: frame with linear module, load cell, plate and press ram |
| `rahmen_druck.py` | Generates the frame; all dimensions are at the top of the file (comments in German) |
| `frame-alu.FCStd` | Aluminium design the printed frame is based on; the script takes the mounted parts from it |

The electronics housings are not included yet.

## Printing

- **Build volume:** 150 × 140 × 202 mm, upright, without supports.
- **Material:** PLA is the stiffest choice as long as the frame stays below about 45 °C. PETG withstands more heat but
  deflects about 1.7 times as much.
- **Frame settings:** 0.2 mm layers, 6 perimeters (≥ 2.7 mm), 6 top and bottom layers, 40 % gyroid infill; about
  1.3 kg of PLA.

## Assembly

| Connection | Parts |
|---|---|
| Linear module (hole pattern 60 × 85 mm) | 4 × M6 through the 25 mm thick back, large washers (DIN 9021) on the rear |
| Load cell (pocket Ø 25.3 mm) | 3 × M3 × 16 countersunk (ISO 10642) from below, 20 mm bolt circle |
| Housings on the back | 8 × M3 heat-set inserts (hole Ø 4 mm, 7 mm deep) |

1. Retighten the M6 screws after a day, because the plastic settles.
2. The load cell cable leaves through the side of the base. Give it a strain relief.
3. Run the [stiffness check](../README.md#stiffness-check-up-to-20-kg) after assembly.

## Stiffness

Calculated (finite elements, PLA, 40 % infill, 500 N on the load cell): the load cell seat drops by 0.08 mm with
tight M6 screws and by 0.12 mm with loose ones. The aluminium design printed with the same settings gives 0.17 mm and
0.32 mm. These are not measured values.

## Regenerating the frame

With FreeCAD (tested with 26.3), from the project folder:

```
"C:/Program Files/FreeCAD 26.3/bin/freecadcmd.exe" 3dprint/rahmen_druck.py
```

This overwrites `rahmen-druck.stl`, `.step` and `.FCStd`. The script also checks for collisions with the mounted parts.

## Licence

[CC BY-NC-SA 4.0](../LICENSE), like the whole project.
