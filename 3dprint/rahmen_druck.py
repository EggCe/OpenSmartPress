"""Pressenrahmen für den 3D-Druck – organische, steife Variante von frame-alu.FCStd (Körper "Rahmen").

Erzeugt mit FreeCAD (getestet 26.3):
    "C:/Program Files/FreeCAD 26.3/bin/freecadcmd.exe" 3dprint/rahmen_druck.py
Ausgabe neben diesem Skript:
    rahmen-druck.stl    druckfertig orientiert (stehend, Unterseite auf dem Bett, Z = Pressachse)
    rahmen-druck.step   in Einbaulage (Koordinaten wie frame-alu.FCStd), zum Weiterbearbeiten
    rahmen-druck.FCStd  Rahmen + Linearmodul, Zelle, Teller, Pressstempel aus frame-alu.FCStd zum Ansehen

Koordinaten wie frame-alu.FCStd: x nach hinten (Rücken bei x 140), y = Pressachse nach oben, z quer (0..140).

Schnittstellen wie beim Alu-Rahmen (unverändert): Anlagefläche Linearmodul x = 140 mit 4 x M6 (y 102/187,
z 40/100), Modulsockel-Oberkante y = 69, Zellentasche Ø25,3 (y 15..34) mit Kabelschlitz, Tellerfreistich Ø40,3
(y 26..34), 3 x M3 Zellenschrauben auf r = 10, Lochbilder der Gehäuse auf der Rückseite (M3).

Geändert für Druck und Steifigkeit (Begründung: FE-Vergleich unten):
- Wangen 24 statt 10 mm dick (bis 6 mm an Modul/Stempel heran), Kontur organisch: vorne ausgebaucht, oben an den
  oberen M6 voller, weich in Basis und Rücken übergehend. Zwei Durchbrüche je Wange (F1 mit Sicht auf die
  Matrize) und zwei flache Mulden dort, wo ein Durchbruch das Schubfeld Wange/Rücken schwächen würde.
- Basis 10 mm nach unten verlängert (y 0..34): Boden unter der Zelle 15 statt 5 mm (die Basisplatte beult sich
  sonst unter der Zelle zwischen den Wangen durch).
- Rücken 25 statt 15 mm (Rückseite x = 165): Gehäuse sitzen 10 mm weiter hinten, M6-Schrauben 10 mm länger.
- Ecke Modulsockel/Rücken scharf mit 45°-Freistich (Modulkante liegt sauber an beiden Flächen an).
- Kabel der Zelle: aus dem Schlitz waagerecht durch die Basis zur Seite (z = 0) statt nach unten
  (Unterseite bleibt ganz eben: Betthaftung, Aufstellfläche).
- Gehäuse-Löcher für M3-Gewindeeinsätze (wie gehaeuse_steuerplatine.py), Zellenschrauben von unten in 3 mm tiefen
  Senkungen.

Druck: stehend wie eingebaut (die STL ist so ausgerichtet), ohne Stützen – so liegen alle Biegespannungen des
C-Rahmens in den Wangenebenen, die Zellentasche wird rund und der Taschenboden eben. Waagerechte Bohrungen als
Tropfen (Spitze oben), Fenster und Mulden laufen oben spitz zu (nur ~1 mm an der Spitze flacher als 50°, wird
überbrückt; das Skript meldet die Überhänge). Unterkante mit 1-mm-Fase gegen den Elefantenfuß.
Druckraum 150 x 140 x 202 mm (passt auf Prusa MK4S und Kobra 2 Max).
- Material: PLA ist am steifsten (E ≈ 3,5 GPa) und kriecht bei Raumtemperatur kaum – solange der Rahmen unter
  ca. 45 °C bleibt. PETG (E ≈ 2 GPa) hält mehr Wärme aus, biegt sich aber ca. 1,7-mal so stark.
- Einstellungen: 0,2 mm Schicht, 6 Wandlinien (≥ 2,7 mm), 6 obere/untere Schichten, Gyroid 40 % (mehr Füllung
  macht den Rahmen spürbar steifer, siehe FE-Vergleich; Filament bei 40 % ca. 1,3 kg PLA).
- Schrauben: Linearmodul 4 x M6, 10 mm länger als am Alu-Rahmen, mit großen Scheiben (DIN 9021) auf der Rückseite;
  nach einem Tag nachziehen (Kunststoff setzt sich, Vorspannung hält die Modulanlage satt). Zelle 3 x M3 x 16
  Senkkopf (ISO 10642) von unten (Kopf 3 mm versenkt, 4 mm Gewinde in der Zelle). Gehäuse: 8 x M3-Gewindeeinsatz
  (Loch Ø4, 7 tief). Kabelzugentlastung extra (das Zellenkabel trägt nur 10 kg).
- Nach dem Einbau die Steifigkeitsprüfung (/geraet) neu laufen lassen; die Firmware rechnet die Rahmen-
  nachgiebigkeit heraus, ein steiferer Rahmen verkleinert Korrektur und Hysterese.

FE-Vergleich (linear-elastisch, Voxel 2 mm, CalculiX; Last 500 N auf die Zellenauflage, Linearmodul starr;
"Ring" = nur Ringe r 8 mm um die M6 fest = lose Schrauben, "Fläche" = ganze Modulanlage fest = vorgespannte
Schrauben; "gedruckt" = 2,7 mm Wand massiv, Kern Gyroid 40 % mit 20 % Modul; PLA):
    Absenkung der Zellenauflage [mm]       Ring    Fläche   Kippung (Ring)
    Alu-Rahmen gedruckt, massiv            0,176   0,090    2,2 mrad
    Alu-Rahmen gedruckt, 40 % Füllung      0,318   0,174    3,8 mrad
    dieser Rahmen, massiv                  0,052   0,034    0,57 mrad
    dieser Rahmen, 40 % Füllung            0,124   0,082    1,3 mrad
Spannungen bleiben unter 2 MPa (99,9 %): entscheidend ist die Steifigkeit, nicht die Festigkeit. Wirkung der
Einzelmaßnahmen (massiv, Ring): Wangen 24 mm -41 %, Basis nach unten -18 %, Rücken 25 mm -24 %, Fenster F1/F2
+8 % (ein Durchbruch am Rücken hätte allein +15 % gekostet, als Mulde +1 %).
"""
import math
import os
import FreeCAD as App
import Part

HIER = os.path.dirname(os.path.abspath(__file__))
V = App.Vector

# ---------------------------------------------------------------- Schnittstellen (nicht ändern)
MODUL_X = 140.0                  # Anlagefläche Linearmodul (Rücken innen)
MODUL_Z = (30.0, 110.0)          # Modulbreite (Wangen halten Abstand)
MODUL_Y0 = 69.0                  # Modul-Unterkante = Oberkante Modulsockel
SOCKEL_X0 = 85.0                 # Vorderkante Modulsockel (Teller endet bei x 83,2)
M6 = [(102.0, 40.0), (102.0, 100.0), (187.0, 40.0), (187.0, 100.0)]   # (y, z)
M6_D = 6.4
ZELLE_X, ZELLE_Z = 63.0, 70.0
ZELLE_D, ZELLE_Y0 = 25.3, 15.0   # Tasche Ø, Taschenboden (Zellen-Auflage)
TELLER_D, TELLER_Y0 = 40.3, 26.0  # Freistich für den Teller
SCHLITZ_B, SCHLITZ_Z = 8.0, 44.0  # Kabelschlitz: Breite, Ende (Mitte des Halbkreises)
ZELLE_M3_R = 10.0
ZELLE_M3_WINKEL = (90.0, 210.0, 330.0)   # Lochkreis um (x 63, z 70): z = 70 + r sin, x = 63 + r cos
GEHAEUSE_M3 = [(48.0, 14.72), (71.0, 14.72), (48.0, 125.27), (71.0, 125.27),       # (y, z) auf der Rückseite
               (126.6, 114.6), (161.6, 114.6), (161.6, 35.0), (126.6, 35.0)]

# ---------------------------------------------------------------- Hülle und Verstärkungen (mm)
X_VORNE, X_HINTEN = 15.0, 165.0  # Alu: 15 / 155
Y_UNTEN, Y_OBEN = 0.0, 202.0     # Alu: 10 / 202
BREITE = 140.0                   # z
BASIS_OBEN = 34.0                # Oberkante Basis (wie Alu)
WANGE = 24.0                     # Wangendicke (Alu 10); Modul/Stempel bei z 30..110 -> 6 mm Luft
BASIS_ECKE_R = 12.0              # Rundung der vorderen Basisecken (Draufsicht; größer kostet Steifigkeit am
                                 # hoch belasteten unteren Wangenrand)
# Vorderkontur der Wange (x, y), von oben (Tangente waagerecht) nach unten (läuft waagerecht in die Basis)
KONTUR = [(106.0, 202.0), (82.0, 191.0), (63.0, 170.0), (49.0, 141.0), (40.0, 111.0), (35.0, 82.0),
          (33.0, 58.0), (28.0, 41.0), (21.0, 34.0)]
OBEN_HINTEN_R = 10.0             # Rundung Rücken oben hinten (Seitenansicht)
# Fenster in den Wangen (Seitenansicht x, y; geschlossene Spline durch die Punkte). Lage nach dem FE-Spannungsbild
# in gering beanspruchten Zonen, Stege >= 12 mm, Rand an der Kontur >= 14 mm. Druck stehend: jede Fensterdecke
# läuft oben spitz zu (nur die letzten ~2 mm flacher als 45°, wird überbrückt).
FENSTER = [
    # F1 unten vorn, Sicht auf Matrize und Teller
    [(57.0, 48.0), (66.0, 53.0), (70.0, 64.0), (68.0, 76.0), (62.5, 86.0), (59.5, 90.0), (56.0, 85.0),
     (51.0, 73.0), (49.0, 61.0), (51.0, 52.0)],
    # F2 Mitte vorn, entlang der Kontur
    [(75.0, 107.0), (84.0, 115.0), (88.0, 130.0), (88.0, 146.0), (84.0, 160.0), (81.0, 164.0), (76.5, 156.0),
     (68.0, 139.0), (63.0, 124.0), (65.0, 112.0)],
]
# Mulden (Taschen) von außen in die Wangen: (Tiefe, Punkte). Dort, wo ein Durchbruch zu viel Steifigkeit kostet
# (Schubfeld Wange/Rücken) oder die Wange ohnehin am Sockel anliegt.
TASCHEN = [
    # T1 Mitte hinten am Rücken (als Durchbruch +15 % Absenkung)
    (6.0, [(103.0, 92.0), (113.0, 96.0), (122.0, 108.0), (125.0, 128.0), (122.0, 150.0), (117.0, 166.0),
           (114.0, 170.0), (109.0, 162.0), (102.0, 140.0), (98.0, 118.0), (98.0, 100.0)]),
    # T2 untere hintere Ecke neben dem Modulsockel (kaum beansprucht)
    (14.0, [(112.0, 43.0), (125.0, 46.0), (130.0, 53.0), (128.0, 60.0), (122.0, 68.0), (116.0, 77.0),
            (113.5, 80.0), (111.0, 77.0), (104.0, 68.0), (98.0, 60.0), (97.0, 53.0), (100.0, 46.0)]),
]

# Rundungen
R_WANGE_BASIS = 10.0             # Hohlkehle Wange innen / Basis oben
R_WANGE_RUECKEN = 4.0            # Hohlkehle Wange innen / Rücken innen (Modul ab z 30: 2 mm Luft)
R_WANGE_SOCKEL = 4.0             # Hohlkehle Wange innen / Sockel oben
R_KANTE = 4.0                    # äußere Kanten der Wangenkontur
R_FENSTER = 2.5                  # Fensterkanten
FASE_UNTEN = 1.0                 # Fase am Bett
FREISTICH = 1.5                  # Freistich in der Modulecke (Raute, halbe Diagonale)

# Bohrungen / Befestigung
EINSATZ_D, EINSATZ_T = 4.0, 7.0  # M3-Gewindeeinsatz (Loch Ø, Tiefe; Einsatz 5,7 lang)
M3_D = 3.4
M3_SENK_D = 6.6                  # Senkung 90° für ISO 10642 M3
M3_VERSENKT = 3.0                # Senkkopf 3 mm tief versenkt -> M3 x 16 greift 4 mm in die Zelle
KABEL_D = 8.0                    # Kabeltunnel (Tropfen), Mitte bei y = ZELLE_Y0 + KABEL_D/2

# ---------------------------------------------------------------- Hilfen


def kasten(x0, x1, y0, y1, z0, z1):
    return Part.makeBox(x1 - x0, y1 - y0, z1 - z0, V(x0, y0, z0))


def zyl_y(x, z, y0, y1, d):
    return Part.makeCylinder(d / 2, y1 - y0, V(x, y0, z), V(0, 1, 0))


def tropfen_x(y, z, x0, x1, d):
    """waagerechte Bohrung in x-Richtung, Spitze nach +y (beim Druck oben)"""
    r = d / 2
    k = Part.makeCylinder(r, x1 - x0, V(x0, y, z), V(1, 0, 0))
    s = r / math.sqrt(2)
    dreieck = Part.makePolygon([V(x0, y + s, z - s), V(x0, y + r * math.sqrt(2), z), V(x0, y + s, z + s),
                                V(x0, y + s, z - s)])
    return k.fuse(Part.Face(dreieck).extrude(V(x1 - x0, 0, 0)))


def tropfen_z(x, y, z0, z1, d):
    """waagerechte Bohrung in z-Richtung, Spitze nach +y"""
    r = d / 2
    k = Part.makeCylinder(r, z1 - z0, V(x, y, z0), V(0, 0, 1))
    s = r / math.sqrt(2)
    dreieck = Part.makePolygon([V(x - s, y + s, z0), V(x, y + r * math.sqrt(2), z0), V(x + s, y + s, z0),
                                V(x - s, y + s, z0)])
    return k.fuse(Part.Face(dreieck).extrude(V(0, 0, z1 - z0)))


def kontur_kante():
    pts = [V(x, y, 0) for x, y in KONTUR]
    bs = Part.BSplineCurve()
    bs.interpolate(pts, InitialTangent=V(-1, 0, 0), FinalTangent=V(-1, 0, 0))
    return bs.toShape()


def wangen_profil():
    """Seitenansicht der Wange (z = 0) als Fläche: Basisstreifen + Wange + Rücken"""
    k = kontur_kante()
    r = OBEN_HINTEN_R
    x0t, y0t = KONTUR[0]
    xl, yl = KONTUR[-1]
    kanten = [
        Part.LineSegment(V(X_HINTEN - r, Y_OBEN, 0), V(x0t, y0t, 0)).toShape(),
        k,
        Part.LineSegment(V(xl, yl, 0), V(X_VORNE, BASIS_OBEN, 0)).toShape(),
        Part.LineSegment(V(X_VORNE, BASIS_OBEN, 0), V(X_VORNE, Y_UNTEN, 0)).toShape(),
        Part.LineSegment(V(X_VORNE, Y_UNTEN, 0), V(X_HINTEN, Y_UNTEN, 0)).toShape(),
        Part.LineSegment(V(X_HINTEN, Y_UNTEN, 0), V(X_HINTEN, Y_OBEN - r, 0)).toShape(),
        Part.ArcOfCircle(Part.Circle(V(X_HINTEN - r, Y_OBEN - r, 0), V(0, 0, 1), r), 0, math.pi / 2).toShape(),
    ]
    w = Part.Wire(Part.__sortEdges__(kanten))
    assert w.isClosed(), "Wangenprofil nicht geschlossen"
    f = Part.Face(w)
    for pts in FENSTER:
        f = f.cut(spline_flaeche(pts))
    return f


def spline_flaeche(pts):
    bs = Part.BSplineCurve()
    bs.interpolate([V(x, y, 0) for x, y in pts], PeriodicFlag=True)
    return Part.Face(Part.Wire(bs.toShape()))


def taschen(k):
    for tiefe, pts in TASCHEN:
        t = spline_flaeche(pts).extrude(V(0, 0, tiefe + 1)).translate(V(0, 0, -1))
        k = k.cut(t).cut(t.mirror(V(0, 0, BREITE / 2), V(0, 0, 1)))
    return k.removeSplitter()


def wangen_profil_voll():
    global FENSTER
    f, FENSTER = FENSTER, []
    try:
        return wangen_profil()
    finally:
        FENSTER = f


def kanten_wo(s, test):
    return [e for e in s.Edges if test(e)]


def kurve(e):
    try:
        return e.Curve
    except Exception:
        return None


def gerade_parallel(e, achse, tol=1e-6):
    if not isinstance(kurve(e), Part.Line):
        return False
    d = e.Vertexes[-1].Point - e.Vertexes[0].Point
    if d.Length < 1e-6:
        return False
    d.normalize()
    return abs(abs(d[achse]) - 1) < tol


def nahe(a, b, tol=0.05):
    return abs(a - b) < tol


def runden(s, kanten, r, name):
    """Rundet alle Kanten auf einmal; scheitert das, Kante für Kante (über die Lage wiedergefunden)."""
    if not kanten:
        print("  (keine Kanten für %s)" % name)
        return s
    try:
        n = s.makeFillet(r, kanten)
        assert n.isValid()
        print("  Rundung %s: %d Kanten r %.1f" % (name, len(kanten), r))
        return n
    except Exception:
        pass
    mitten = [e.valueAt(0.5 * (e.FirstParameter + e.LastParameter)) for e in kanten]
    ok, fehl = 0, 0
    for p in mitten:
        treffer = [e for e in s.Edges if e.distToShape(Part.Vertex(p))[0] < 1e-4]
        if not treffer:
            continue
        try:
            n = s.makeFillet(r, treffer[:1])
            assert n.isValid()
            s, ok = n, ok + 1
        except Exception:
            fehl += 1
    print("  Rundung %s einzeln: %d ok, %d ausgelassen (r %.1f)" % (name, ok, fehl, r))
    return s


# ---------------------------------------------------------------- Körper


def rahmen():
    profil = wangen_profil()
    wange_l = profil.extrude(V(0, 0, WANGE))
    wange_r = wange_l.mirror(V(0, 0, BREITE / 2), V(0, 0, 1))
    basis = kasten(X_VORNE, X_HINTEN, Y_UNTEN, BASIS_OBEN, 0, BREITE)
    ruecken = kasten(MODUL_X, X_HINTEN, Y_UNTEN, Y_OBEN, 0, BREITE)
    # Rücken oben hinten gerundet wie die Wangen
    r = OBEN_HINTEN_R
    ecke = kasten(X_HINTEN - r, X_HINTEN + 1, Y_OBEN - r, Y_OBEN + 1, -1, BREITE + 1).cut(
        Part.makeCylinder(r, BREITE + 4, V(X_HINTEN - r, Y_OBEN - r, -2), V(0, 0, 1)))
    ruecken = ruecken.cut(ecke)
    sockel = kasten(SOCKEL_X0, MODUL_X, BASIS_OBEN, MODUL_Y0, WANGE - 1, BREITE - WANGE + 1)
    k = wange_l.fuse([wange_r, basis, ruecken, sockel]).removeSplitter()
    # vordere Basisecken in der Draufsicht runden (über die ganze Höhe)
    r = BASIS_ECKE_R
    for z, zc in ((0.0, r), (BREITE, BREITE - r)):
        zl = -1 if z == 0 else BREITE - r
        werkzeug = kasten(X_VORNE - 1, X_VORNE + r, -1, Y_OBEN + 1, zl, zl + r + 1).cut(
            Part.makeCylinder(r, Y_OBEN + 4, V(X_VORNE + r, -2, zc), V(0, 1, 0)))
        k = k.cut(werkzeug)
    k = k.removeSplitter()
    assert k.isValid()

    # Hohlkehlen innen (ebene Flächen, gerade Kanten)
    zi = (WANGE, BREITE - WANGE)
    # Wange/Basis: Kehle als Streifen entlang x, an der Wangenkontur beschnitten (makeFillet scheitert dort,
    # weil die Kontur tangential in die Basis läuft)
    r = R_WANGE_BASIS
    kontur_prisma = wangen_profil_voll().extrude(V(0, 0, BREITE + 2)).translate(V(0, 0, -1)).common(
        kasten(KONTUR[-1][0] + 5, X_HINTEN, Y_UNTEN, Y_OBEN, -1, BREITE + 1))   # nicht bis in die Konturlandung
    for z, s in ((WANGE, 1), (BREITE - WANGE, -1)):
        quad = kasten(X_VORNE, SOCKEL_X0, BASIS_OBEN - 0.01, BASIS_OBEN + r, min(z, z + s * r), max(z, z + s * r))
        rund = Part.makeCylinder(r, SOCKEL_X0 - X_VORNE + 2, V(X_VORNE - 1, BASIS_OBEN + r, z + s * r), V(1, 0, 0))
        k = k.fuse(quad.cut(rund).common(kontur_prisma))
    k = taschen(k.removeSplitter())
    k = runden(k, kanten_wo(k, lambda e: gerade_parallel(e, 0) and nahe(e.BoundBox.YMin, MODUL_Y0)
                            and any(nahe(e.BoundBox.ZMin, z) for z in zi)), R_WANGE_SOCKEL, "Wange/Sockel")
    k = runden(k, kanten_wo(k, lambda e: gerade_parallel(e, 1) and nahe(e.BoundBox.XMin, MODUL_X)
                            and any(nahe(e.BoundBox.ZMin, z) for z in zi) and e.BoundBox.YMin >= MODUL_Y0 - 0.1),
               R_WANGE_RUECKEN, "Wange/Rücken")
    # Kanten in den Wangenebenen: Kontur, Fenster, Oberkante, Rückseite (aussen und innen)
    def in_wangenebene(e, ebenen):
        bb = e.BoundBox
        return any(nahe(bb.ZMin, z) and nahe(bb.ZMax, z) for z in ebenen)

    def fensterkante(e):
        bb = e.BoundBox
        return (not isinstance(kurve(e), Part.Line) and bb.YMin > BASIS_OBEN + 5 and bb.XMax < MODUL_X - 5
                and bb.XMin > KONTUR[-1][0] + 10 and bb.YMax < Y_OBEN - 15
                and any(kontur_abstand(x, y) > 6 for x, y in ((bb.XMin, bb.YMin), (bb.XMax, bb.YMax))))

    def konturkante(e):
        bb = e.BoundBox
        return (not isinstance(kurve(e), Part.Line) and not fensterkante(e) and bb.YMax > BASIS_OBEN + 5
                and bb.XMin < MODUL_X)
    k = runden(k, kanten_wo(k, lambda e: in_wangenebene(e, (0.0, BREITE)) and konturkante(e)), R_KANTE,
               "Kontur aussen")
    k = runden(k, kanten_wo(k, lambda e: in_wangenebene(e, (WANGE, BREITE - WANGE)) and konturkante(e)), R_KANTE,
               "Kontur innen")
    k = runden(k, kanten_wo(k, lambda e: in_wangenebene(e, (0.0, WANGE, BREITE - WANGE, BREITE))
                            and fensterkante(e)), R_FENSTER, "Fenster")
    # Ecke Modulsockel/Rücken (hier sitzt die untere Hinterkante des Moduls): scharf + Freistich 45° (die Rundung
    # der Wangenkehlen läuft sonst als r 5 in diese Ecke)
    k = k.cut(kasten(MODUL_X - R_WANGE_SOCKEL - 0.5, MODUL_X, MODUL_Y0, MODUL_Y0 + R_WANGE_SOCKEL + 0.5,
                     WANGE + R_WANGE_SOCKEL, BREITE - WANGE - R_WANGE_SOCKEL))
    f = FREISTICH
    raute = Part.makePolygon([V(MODUL_X - f, MODUL_Y0, 0), V(MODUL_X, MODUL_Y0 + f, 0), V(MODUL_X + f, MODUL_Y0, 0),
                              V(MODUL_X, MODUL_Y0 - f, 0), V(MODUL_X - f, MODUL_Y0, 0)])
    k = k.cut(Part.Face(raute).extrude(V(0, 0, BREITE - 2 * WANGE)).translate(V(0, 0, WANGE))).removeSplitter()
    # Die Konturrundungen laufen tangential weiter: über die Oberkanten, die Rückseite oben, die Vorderkante der
    # Basis (über die Eckrundungen) und – innen – über die Hohlkehle Wange/Rücken entlang der Rücken-Oberkante.
    # Eigene Rundungen dieser Kanten vorher lassen die Konturrundung scheitern.
    return k


def kontur_abstand(x, y):
    """grober Abstand eines Punkts von der Vorderkontur (für die Kantenauswahl)"""
    kk = kontur_kante()
    return kk.distToShape(Part.Vertex(V(x, y, 0)))[0]


def bohrungen(k):
    # Zellentasche, Kabelschlitz, Tellerfreistich
    k = k.cut(zyl_y(ZELLE_X, ZELLE_Z, ZELLE_Y0, BASIS_OBEN + 1, ZELLE_D))
    schlitz = kasten(ZELLE_X - SCHLITZ_B / 2, ZELLE_X + SCHLITZ_B / 2, ZELLE_Y0, BASIS_OBEN + 1, SCHLITZ_Z, ZELLE_Z)
    k = k.cut(schlitz.fuse(zyl_y(ZELLE_X, SCHLITZ_Z, ZELLE_Y0, BASIS_OBEN + 1, SCHLITZ_B)))
    k = k.cut(zyl_y(ZELLE_X, ZELLE_Z, TELLER_Y0, BASIS_OBEN + 1, TELLER_D))
    # Kabeltunnel vom Schlitzende waagerecht zur Seite z = 0
    k = k.cut(tropfen_z(ZELLE_X, ZELLE_Y0 + KABEL_D / 2, -1, SCHLITZ_Z, KABEL_D))
    # Zellenschrauben M3 von unten, Senkkopf versenkt
    for w in ZELLE_M3_WINKEL:
        x = ZELLE_X + ZELLE_M3_R * math.cos(math.radians(w))
        z = ZELLE_Z + ZELLE_M3_R * math.sin(math.radians(w))
        k = k.cut(zyl_y(x, z, Y_UNTEN - 1, ZELLE_Y0 + 1, M3_D))
        k = k.cut(zyl_y(x, z, Y_UNTEN - 1, Y_UNTEN + M3_VERSENKT, M3_SENK_D))
        h = (M3_SENK_D - M3_D) / 2
        k = k.cut(Part.makeCone(M3_SENK_D / 2, M3_D / 2, h, V(x, Y_UNTEN + M3_VERSENKT, z), V(0, 1, 0)))
    # Linearmodul M6
    for y, z in M6:
        k = k.cut(tropfen_x(y, z, MODUL_X - 1, X_HINTEN + 1, M6_D))
    # Gehäuse: M3-Gewindeeinsätze von hinten
    for y, z in GEHAEUSE_M3:
        k = k.cut(tropfen_x(y, z, X_HINTEN - EINSATZ_T, X_HINTEN + 1, EINSATZ_D))
    return k


def fase_unten(k):
    kant = kanten_wo(k, lambda e: nahe(e.BoundBox.YMin, Y_UNTEN) and nahe(e.BoundBox.YMax, Y_UNTEN)
                     and e.BoundBox.DiagonalLength > 10)
    try:
        n = k.makeChamfer(FASE_UNTEN, kant)
        assert n.isValid()
        print("  Fase unten: %d Kanten" % len(kant))
        return n
    except Exception as e:
        print("  Fase unten FEHLGESCHLAGEN (%s)" % e)
        return k


# ---------------------------------------------------------------- Prüfungen

ALU = os.path.join(HIER, "frame-alu.FCStd")
# Einbauteile aus frame-alu.FCStd: Linearmodul, Pressstempel, Zelle, Teller
EINBAU = {"Body002": "Linearmodul", "Body003": "Pressstempel", "Body005": "Zelle", "Body006": "Teller"}


def einbauteile():
    if not os.path.exists(ALU):
        print("  (frame-alu.FCStd fehlt: keine Kollisionsprüfung mit den Einbauteilen)")
        return {}
    doc = App.openDocument(ALU, True)
    teile = {name: doc.getObject(obj).Shape.copy() for obj, name in EINBAU.items() if doc.getObject(obj)}
    App.closeDocument(doc.Name)
    return teile


def kollisionen(k, teile):
    """Einbauteile und Freiräume dürfen den Rahmen nicht schneiden (Berührung ist erlaubt)."""
    frei = dict(teile)
    # Freiräume: Matrizenzone über dem Teller, Luft seitlich am Modul/Stempel, Tellerspalt
    frei["Arbeitsraum vor dem Modul"] = kasten(X_VORNE - 5, SOCKEL_X0, 36.0, Y_OBEN + 1, MODUL_Z[0], MODUL_Z[1])
    frei["Modul + 1,5 mm seitlich"] = kasten(SOCKEL_X0 - 37, MODUL_X, MODUL_Y0 + 0.01, Y_OBEN + 1,
                                             MODUL_Z[0] - 1.5, MODUL_Z[1] + 1.5)
    frei["Tellerspalt"] = zyl_y(ZELLE_X, ZELLE_Z, 33.1, BASIS_OBEN + 0.5, TELLER_D - 0.2)
    fehler = 0
    for name, t in frei.items():
        v = t.common(k).Volume
        if v > 0.01:
            print("  KOLLISION %s: %.2f mm³" % (name, v))
            fehler += 1
    print("  Kollisionsprüfung: %d Teile/Freiräume, %s" % (len(frei), "ok" if not fehler else "%d FEHLER" % fehler))
    return fehler


def ueberhaenge(m, grenze=50.0):
    """Abwärts gerichtete Dreiecke steiler als `grenze` Grad gegen die Senkrechte (ohne Bettfläche)."""
    import numpy as np
    P = np.array([[list(p) for p in f.Points] for f in m.Facets])
    n = np.cross(P[:, 1] - P[:, 0], P[:, 2] - P[:, 0])
    a = np.linalg.norm(n, axis=1)
    ok = a > 1e-12
    P, n, a = P[ok], n[ok] / a[ok, None], a[ok] / 2
    zmin = P[:, :, 2].min(axis=1)
    schlecht = (n[:, 2] < -math.sin(math.radians(grenze))) & (zmin > 0.05)
    flaeche = a[schlecht].sum()
    print("  Überhänge > %.0f°: %.0f mm² (ohne Bett)" % (grenze, flaeche))
    if flaeche > 0:
        # nach Ort gruppieren (10-mm-Zellen, zurückgerechnet in Einbaulage x, y, z), damit man sieht, wo
        c = P[schlecht].mean(axis=1)
        c = np.round(np.column_stack([c[:, 0] + X_VORNE, c[:, 2], BREITE - c[:, 1]]) / 10) * 10
        zellen, inv = np.unique(c, axis=0, return_inverse=True)
        fl = np.bincount(inv.ravel(), weights=a[schlecht])
        for i in np.argsort(-fl)[:12]:
            print("    bei x %4.0f y %4.0f z %4.0f: %6.1f mm²" % (zellen[i][0], zellen[i][1], zellen[i][2], fl[i]))
    return flaeche


# ---------------------------------------------------------------- Ausgabe
if __name__ in ("__main__", "rahmen_druck"):
    # Versuchsschalter (Umgebung): RAHMEN_FENSTER / RAHMEN_TASCHEN="0,1" oder "keine",
    # RAHMEN_AUS=<Dateiname ohne Endung>, RAHMEN_STL=0
    if os.environ.get("RAHMEN_FENSTER"):
        wahl = os.environ["RAHMEN_FENSTER"]
        FENSTER = [] if wahl == "keine" else [FENSTER[int(i)] for i in wahl.split(",")]
    if os.environ.get("RAHMEN_TASCHEN"):
        wahl = os.environ["RAHMEN_TASCHEN"]
        TASCHEN = [] if wahl == "keine" else [TASCHEN[int(i)] for i in wahl.split(",")]
    aus = os.environ.get("RAHMEN_AUS", os.path.join(HIER, "rahmen-druck"))
    k = rahmen()
    k = bohrungen(k)
    k = fase_unten(k)
    k = k.removeSplitter()
    assert k.isValid(), "Rahmen ungültig"
    bb = k.optimalBoundingBox()
    print("Rahmen: x %.1f..%.1f  y %.1f..%.1f  z %.1f..%.1f mm, Volumen %.0f cm³" % (
        bb.XMin, bb.XMax, bb.YMin, bb.YMax, bb.ZMin, bb.ZMax, k.Volume / 1000))
    k.exportStep(aus + ".step")
    if os.environ.get("RAHMEN_STL", "1") == "1":
        import MeshPart
        # Druckorientierung: y (Pressachse) -> Z nach oben
        d = k.copy()
        d.rotate(V(0, 0, 0), V(1, 0, 0), 90)
        b = d.optimalBoundingBox()
        d.translate(V(-b.XMin, -b.YMin, -b.ZMin))
        m = MeshPart.meshFromShape(Shape=d, LinearDeflection=0.04, AngularDeflection=0.3, Relative=False)
        m.write(aus + ".stl")
        b = d.optimalBoundingBox()
        print("STL: %d Dreiecke, Druckraum %.0f x %.0f x %.0f mm, geschlossen: %s" % (
            m.CountFacets, b.XLength, b.YLength, b.ZLength, m.isSolid()))
        ueberhaenge(m)
    teile = einbauteile()
    kollisionen(k, teile)
    if os.environ.get("RAHMEN_FCSTD", "1") == "1":
        if os.path.exists(aus + ".FCStd"):
            os.remove(aus + ".FCStd")   # sonst legt FreeCAD eine .FCBak-Sicherung an
        doc = App.newDocument("rahmen_druck")
        doc.addObject("Part::Feature", "Rahmen").Shape = k
        for name, t in teile.items():
            doc.addObject("Part::Feature", name).Shape = t
        doc.saveAs(aus + ".FCStd")
        App.closeDocument(doc.Name)
