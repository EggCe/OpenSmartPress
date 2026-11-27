"""Gehäuse für die Steuerplatine (pcb/steuerplatine, 126 x 55 mm): Unterteil + Deckel, 3D-Druck.

Erzeugt mit FreeCAD (getestet 1.1):
    "C:/Program Files/FreeCAD 1.1/bin/freecadcmd.exe" 3dprint/gehaeuse_steuerplatine.py
Ausgabe neben diesem Skript: gehaeuse-unterteil.stl, gehaeuse-deckel.stl (beide druckfertig orientiert) und
gehaeuse.FCStd (Gehäuse + Platinen-Attrappe mit gesteckten Schraubsteckern zum Ansehen).

Koordinaten: X = KiCad-x, Y = 55 - KiCad-y (Platine liegt auf X 0..126, Y 0..55), Z nach oben, Z = 0 Boden außen.
Vorne (Y = 0, KiCad-Unterkante): J2 HB808C, Pico-USB. Hinten (Y = 55): J4 Taster, J3 Wägezelle. Links: J1 24 V.
Antenne des Pico W hinten rechts: dort nur Kunststoff; für die Deckelschrauben rechts möglichst Nylonschrauben.

Befestigung der Platine: vier M3-Gewindeeinsätze (Einschmelzmuttern) in den Domen, M3 x 6. Deckel: vier M3 x 10
in Einsätzen der seitlichen Säulen. Montage: zwei Laschen links/rechts mit Langloch für M5 (z. B. Nutenstein 2020).

Am Ende prüft das Skript, dass Platine, Bauteile und gesteckte Stecker das Gehäuse nicht berühren.
"""
import os
import FreeCAD as App
import Part
import Mesh

HIER = os.path.dirname(os.path.abspath(__file__))

# ---------------------------------------------------------------- Parameter (mm)
PL_B, PL_T, PL_D = 126.0, 55.0, 1.6          # Platine
WAND = 2.4                                    # Wandstärke
BODEN = 2.4                                   # Bodenstärke
DECKEL = 2.4                                  # Deckelstärke
SPALT = dict(links=1.0, rechts=1.0, hinten=1.0, vorne=2.0)  # Platinenrand -> Innenwand (vorne: Pico-USB steht 1,3 mm über)
DOM_H = 5.0                                   # Höhe Platinendom (THT-Pins unten max. ca. 3,5 mm)
DOM_D = 7.0
EINSATZ_D, EINSATZ_T = 4.0, 5.5               # Loch für M3-Gewindeeinsatz (Datenblatt des Einsatzes prüfen)
LUFT_OBEN = 21.0                              # Platinenoberseite -> Deckelunterseite (Pico auf Buchsen + USB-Stecker)
LIPPE_H, LIPPE_W, LIPPE_SPIEL = 3.0, 1.6, 0.25  # Zentrierrand am Deckel
SAEULE_D = 9.0                                # Säulen für Deckelschrauben (außen an den Seitenwänden)
SCHRAUBE_D, KOPF_D, KOPF_T = 3.4, 6.2, 1.6    # Deckel: Durchgang M3, Senkung für Zylinderkopf
LOCH = [(3.5, 3.5), (3.5, 51.5), (122.5, 3.5), (122.5, 51.5)]  # KiCad-Koordinaten der M3-Löcher
SCHRIFT = r"C:/Windows/Fonts/arialbd.ttf"
GRAVUR = 0.6

# abgeleitet
Z_PL_U = BODEN + DOM_H                        # Platinenunterseite
Z_PL_O = Z_PL_U + PL_D                        # Platinenoberseite
Z_INNEN_O = Z_PL_O + LUFT_OBEN                # Oberkante Unterteil = Deckelunterseite
IX0, IX1 = -SPALT['links'], PL_B + SPALT['rechts']
IY0, IY1 = -SPALT['vorne'], PL_T + SPALT['hinten']
AX0, AX1, AY0, AY1 = IX0 - WAND, IX1 + WAND, IY0 - WAND, IY1 + WAND


def ky(y):
    """KiCad-y -> Y"""
    return PL_T - y


def box(x0, x1, y0, y1, z0, z1):
    return Part.makeBox(x1 - x0, y1 - y0, z1 - z0, App.Vector(x0, y0, z0))


def zyl(x, y, z0, z1, d, achse=App.Vector(0, 0, 1)):
    return Part.makeCylinder(d / 2, z1 - z0, App.Vector(x, y, z0), achse)


def rundbox(x0, x1, y0, y1, z0, z1, r):
    """Quader mit senkrecht gerundeten Kanten"""
    b = box(x0, x1, y0, y1, z0, z1)
    kanten = [k for k in b.Edges if abs(k.Vertexes[0].Point.z - k.Vertexes[1].Point.z) > 1e-6]
    return b.makeFillet(r, kanten)


# ---------------------------------------------------------------- Ausschnitte (KiCad-Daten aus entwurf.py)
def stecker_ausschnitt(xm, n, seite):
    """Schraubstecker WJ15EDGK-3.81 (Querschnitt N*3,81+0,88 x 11,3) durch die Wand stecken"""
    b = n * 3.81 + 0.88 + 1.0
    z0, z1 = Z_PL_O - 2.0, Z_PL_O + 11.5
    if seite == 'hinten':
        return box(xm - b / 2, xm + b / 2, IY1 - 1, AY1 + 1, z0, z1)
    return box(xm - b / 2, xm + b / 2, AY0 - 1, IY0 + 1, z0, z1)


AUSSCHNITTE = [
    stecker_ausschnitt(18.19, 3, 'hinten'),    # J4 START/STOPP/GND, Pins x 22 .. 14,38
    stecker_ausschnitt(52.38, 5, 'hinten'),    # J3 Wägezelle, Pins x 60 .. 44,76
    stecker_ausschnitt(76.335, 8, 'vorne'),    # J2 HB808C, Pins x 63 .. 89,67
]
# J1 Hohlbuchse DC-005 (Achse ca. 6,5 mm über Platine), Stecker-Ø bis ca. 10 mm
J1_Y, J1_Z = ky(38.0), Z_PL_O + 6.5
AUSSCHNITTE.append(zyl(AX0 - 1, J1_Y, 0, WAND + 3, 11.0, App.Vector(1, 0, 0)).translate(App.Vector(0, 0, J1_Z)))
# Pico-USB (Micro-B): Pico auf Buchsenleiste 8,5 + Stiftleiste 2,5 -> Pico-Oberseite 12 mm, Buchsenmitte ca. 13,3 mm
USB_X, USB_Z = 107.61, Z_PL_O + 13.3
AUSSCHNITTE.append(rundbox(USB_X - 6.5, USB_X + 6.5, AY0 - 1, IY0 + 1, USB_Z - 4.5, USB_Z + 4.5, 1.5))

SAEULEN = [(AX0 - SAEULE_D / 2 + 1.0, AY0 + 7), (AX0 - SAEULE_D / 2 + 1.0, AY1 - 7),
           (AX1 + SAEULE_D / 2 - 1.0, AY0 + 7), (AX1 + SAEULE_D / 2 - 1.0, AY1 - 7)]


# ---------------------------------------------------------------- Unterteil
def unterteil():
    k = rundbox(AX0, AX1, AY0, AY1, 0, Z_INNEN_O, 2.0)
    for x, y in SAEULEN:
        k = k.fuse(zyl(x, y, 0, Z_INNEN_O, SAEULE_D))  # überlappt die Wand um 1 mm
    # Montagelaschen links/rechts, Langloch für M5
    ym = (AY0 + AY1) / 2
    for s in (-1, 1):
        xr = AX0 if s < 0 else AX1
        lasche = rundbox(min(xr, xr + s * 18), max(xr, xr + s * 18), ym - 9, ym + 9, 0, 4.0, 3.0)
        lasche = lasche.fuse(box(min(xr, xr - s * 3), max(xr, xr - s * 3), ym - 9, ym + 9, 0, 4.0))
        k = k.fuse(lasche)
        lx = xr + s * 10.0  # Langloch 5,5 breit, 3 mm Verstellweg je Richtung, 2,25 mm Steg am Ende
        k = k.cut(rundbox(lx - 3.0 - 2.75, lx + 3.0 + 2.75, ym - 2.75, ym + 2.75, -1, 5, 2.7))
    k = k.cut(box(IX0, IX1, IY0, IY1, BODEN, Z_INNEN_O + 1))
    for x, y in LOCH:
        k = k.fuse(zyl(x, ky(y), BODEN - 0.5, Z_PL_U, DOM_D))
        k = k.cut(zyl(x, ky(y), Z_PL_U - EINSATZ_T, Z_PL_U + 1, EINSATZ_D))
    for x, y in SAEULEN:
        k = k.cut(zyl(x, y, Z_INNEN_O - 7.0, Z_INNEN_O + 1, EINSATZ_D))
    for a in AUSSCHNITTE:
        k = k.cut(a)
    return k.removeSplitter()


# ---------------------------------------------------------------- Deckel (gebaut in Einbaulage)
def text(t, xm, ym, hoehe, z_oben):
    """Schrift zentriert bei (xm, ym), GRAVUR tief ab z_oben (None, wenn die Schriftart fehlt)"""
    if not os.path.exists(SCHRIFT):
        return None
    flaechen = []
    for zeichen in Part.makeWireString(t, SCHRIFT, hoehe):
        if zeichen:
            flaechen.append(Part.Face(zeichen, 'Part::FaceMakerBullseye'))
    if not flaechen:
        return None
    k = Part.makeCompound(flaechen)
    bb = k.BoundBox
    k.translate(App.Vector(xm - (bb.XMin + bb.XMax) / 2, ym - (bb.YMin + bb.YMax) / 2, z_oben - GRAVUR))
    return k.extrude(App.Vector(0, 0, GRAVUR + 1))


def deckel():
    z0, z1 = Z_INNEN_O, Z_INNEN_O + DECKEL
    k = rundbox(AX0, AX1, AY0, AY1, z0, z1, 2.0)
    for x, y in SAEULEN:
        k = k.fuse(zyl(x, y, z0, z1, SAEULE_D))
    # Zentrierrand innen
    s = LIPPE_SPIEL
    rand = box(IX0 + s, IX1 - s, IY0 + s, IY1 - s, z0 - LIPPE_H, z0)
    rand = rand.cut(box(IX0 + s + LIPPE_W, IX1 - s - LIPPE_W, IY0 + s + LIPPE_W, IY1 - s - LIPPE_W, z0 - LIPPE_H - 1, z0))
    k = k.fuse(rand)
    for x, y in SAEULEN:
        k = k.cut(zyl(x, y, z0 - 1, z1 + 1, SCHRAUBE_D))
        k = k.cut(zyl(x, y, z1 - KOPF_T, z1 + 1, KOPF_D))
    # Lüftung über dem Schaltregler (KiCad x 26..56, y 38..52) und über dem AMS1117
    for i in range(7):
        x = 27.0 + i * 4.5
        k = k.cut(rundbox(x, x + 2.0, ky(52.0), ky(38.0), z0 - 1, z1 + 1, 0.99))
    # Betriebs-LED D5 (KiCad 42,5 / 36,0)
    k = k.cut(zyl(42.5, ky(36.0), z0 - 1, z1 + 1, 3.0))
    for t, x, y, h in (('24 V', 9.0, ky(38.0), 4.0), ('HB808C', 76.3, ky(51.0), 4.0), ('USB', USB_X, ky(51.0), 4.0),
                       ('ZELLE', 52.4, ky(4.5), 4.0), ('START STOPP', 18.2, ky(4.5), 3.2),
                       ('Waegezelle', 82.0, ky(27.0), 7.0)):
        g = text(t, x, y, h, z1)
        if g is not None:
            k = k.cut(g)
    return k.removeSplitter()


# ---------------------------------------------------------------- Platinen-Attrappe (nur Ansicht und Kollisionsprüfung)
def attrappe():
    teile = [box(0, PL_B, 0, PL_T, Z_PL_U, Z_PL_O)]
    o = Z_PL_O

    def kb(x0, x1, y0, y1, h, z=None):  # KiCad-Rechteck mit Höhe über der Platine
        zz = o if z is None else z
        teile.append(box(x0, x1, ky(y1), ky(y0), zz, zz + h))
    kb(-0.55, 15.54, 33.2, 44.8, 11.0)                   # J1
    kb(41.62 + 1, 63.26 - 1, 0.0, 7.25, 9.2)             # J3 Stiftleiste
    kb(11.23 + 1, 25.25 - 1, 0.0, 7.25, 9.2)             # J4
    kb(59.74 + 1, 92.81 - 1, 55.0 - 7.25, 55.0, 9.2)     # J2
    kb(16.0, 24.0, 43.8, 51.8, 10.8)                     # C1 Elko 8 x 10,5 stehend
    kb(96.91, 100.53, 3.52, 55.41, 8.5)                  # J7
    kb(114.69, 118.31, 3.52, 55.41, 8.5)                 # J6
    kb(97.11, 118.11, 3.97, 54.97, 1.0, o + 11.0)        # Pico
    kb(USB_X - 4.0, USB_X + 4.0, 51.0, 56.27, 2.6, o + 12.0)  # Micro-USB-Buchse
    # gesteckte Schraubstecker (11,3 hoch, 9,6 außerhalb der Stiftleiste) und Kabelstummel
    for xm, n, seite in ((18.19, 3, 'h'), (52.38, 5, 'h'), (76.335, 8, 'v')):
        b = n * 3.81 + 0.88
        if seite == 'h':
            teile.append(box(xm - b / 2, xm + b / 2, PL_T, PL_T + 9.6, o - 1.0, o + 10.3))
        else:
            teile.append(box(xm - b / 2, xm + b / 2, -9.6, 0, o - 1.0, o + 10.3))
    teile.append(zyl(-14.0, J1_Y, 0, 13.5, 9.5, App.Vector(1, 0, 0)).translate(App.Vector(0, 0, J1_Z)))  # DC-Stecker
    teile.append(box(USB_X - 5.5, USB_X + 5.5, -12.0, -1.27, USB_Z - 3.5, USB_Z + 3.5))           # USB-Stecker
    return teile


# ---------------------------------------------------------------- Ausgabe
u, d = unterteil(), deckel()
for name, k in (('Unterteil', u), ('Deckel', d)):
    assert k.isValid(), name + ' ungültig'
    print(f'{name}: {k.BoundBox.XLength:.1f} x {k.BoundBox.YLength:.1f} x {k.BoundBox.ZLength:.1f} mm, '
          f'{k.Volume / 1000:.1f} cm³')

assert u.common(box(AX0, AX0 + 1, 10, 11, 10, 11)).Volume > 0.5  # Selbsttest: Prüfung erkennt Überlappung
fehler = 0
for i, t in enumerate(attrappe()):
    for name, k in (('Unterteil', u), ('Deckel', d)):
        v = t.common(k).Volume
        if v > 0.01:
            print(f'KOLLISION Attrappe-Teil {i} mit {name}: {v:.2f} mm³')
            fehler += 1
print('Kollisionsprüfung:', 'OK' if not fehler else f'{fehler} Kollisionen')

doc = App.newDocument('gehaeuse')
for name, k in (('Unterteil', u), ('Deckel', d)):
    doc.addObject('Part::Feature', name).Shape = k
doc.addObject('Part::Feature', 'Platine_Attrappe').Shape = Part.makeCompound(attrappe())
doc.recompute()
doc.saveAs(os.path.join(HIER, 'gehaeuse.FCStd'))

# Druckorientierung: Unterteil wie gebaut, Deckel umgedreht (Oberseite aufs Bett)
dd = d.copy()
dd.rotate(App.Vector(0, 0, 0), App.Vector(1, 0, 0), 180)
dd.translate(App.Vector(0, 0, -dd.BoundBox.ZMin))
for datei, k in (('gehaeuse-unterteil.stl', u), ('gehaeuse-deckel.stl', dd)):
    m = Mesh.Mesh()
    m.addFacets(k.tessellate(0.05))
    m.write(os.path.join(HIER, datei))
    print('geschrieben:', datei)
