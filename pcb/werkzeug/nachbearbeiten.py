"""Nachbearbeitung nach dem Routen (wird von routen.py aufgerufen, auch einzeln lauffähig).

- GND-Flächen: SMD-Pads voll angebunden, THT-Pads mit Wärmefallen (keine "starved thermals")
- feste Verbindungen, die Freerouting nicht kennt (LT3042 OUT–OUTS direkt am Pin)
- zu schmale Halsstellen von Freerouting auf die Mindestbreite verbreitern
- GND-Durchkontaktierungen: an jedem GND-SMD-Pad eine Via mit kurzem Stich, dazu ein Raster über die Fläche,
  überall dort, wo eine Via ohne Abstandsverletzung passt

    "C:/Program Files/KiCad/10.0/bin/python.exe" pcb/werkzeug/nachbearbeiten.py
"""
import math
import os

HIER = os.path.dirname(os.path.abspath(__file__))
PCB = os.path.normpath(os.path.join(HIER, '..', 'steuerplatine', 'steuerplatine.kicad_pcb'))

VIA_D, VIA_BOHR = 0.6, 0.3      # mm
ABSTAND = 0.25                   # mm, etwas mehr als die Regel (0,2)
RAND = 0.8                       # mm zur Platinenkante
RASTER = 5.0                     # mm, Stitching-Raster
MIN_BREITE = 0.127               # mm (JLCPCB-Standard 5 mil; mehr verletzt teils den Abstand)
# zusätzliche Verbindungen auf F.Cu: (Referenz, Pad A, Pad B)
BRUECKEN = [('U6', '9', '10'), ('U6', '8', '11')]  # OUT–OUTS, GND-Pin an das Thermal-Pad


def beschriften(b):
    """Referenzen auf dem Bestückungsdruck neu setzen: waagrecht, außerhalb aller Bauteilflächen (Courtyards) und
    Pads, ohne Überlappung mit anderen Beschriftungen, innerhalb der Platine. Größe 1,0 mm, wo es eng ist 0,8 mm;
    passt nirgends etwas, bleibt die Referenz nur auf der Fab-Lage (Liste wird ausgegeben)."""
    import pcbnew
    mm = pcbnew.FromMM
    rand = b.GetBoardEdgesBoundingBox()
    rand.Inflate(-mm(0.4))

    def box(bb, um=0.0):
        bb = pcbnew.BOX2I(bb.GetPosition(), bb.GetSize())
        bb.Inflate(mm(um))
        return bb

    flaechen = {}
    hindernisse = []   # Courtyards, Pads, Grafik
    harte = []         # nur Pads und Grafik (letzter Versuch: Text darf über fremde Courtyards)
    for fp in b.GetFootprints():
        cy = fp.GetCourtyard(pcbnew.F_CrtYd)
        flaechen[fp.GetReference()] = box(cy.BBox()) if cy.OutlineCount() else box(fp.GetBoundingBox(False))
        hindernisse.append(flaechen[fp.GetReference()])
        for p in fp.Pads():
            hindernisse.append(box(p.GetBoundingBox(), 0.15))
            harte.append(hindernisse[-1])
    for d in b.GetDrawings():
        if d.GetLayer() == pcbnew.F_SilkS:
            hindernisse.append(box(d.GetBoundingBox(), 0.2))
            harte.append(hindernisse[-1])
    gesetzt = []

    def frei(bb, eigene, weich=False):
        if not rand.Contains(bb.GetOrigin()) or not rand.Contains(bb.GetEnd()):
            return False
        for h in (harte if weich else hindernisse) + gesetzt:
            if h is not eigene and h.Intersects(bb):
                return False
        return True

    def reihenfolge(fp):  # große Bauteile zuerst, dann nach Platz
        f = flaechen[fp.GetReference()]
        return -(f.GetWidth() * f.GetHeight())

    ohne = []
    for fp in sorted(b.GetFootprints(), key=reihenfolge):
        t = fp.Reference()
        if fp.GetReference().startswith(('H', 'TP', 'FID')):  # Löcher, Passmarken; Messpunkte tragen den Netznamen
            t.SetVisible(False)
            continue
        t.SetVisible(True)
        t.SetLayer(pcbnew.F_SilkS)
        t.SetKeepUpright(True)
        f = flaechen[fp.GetReference()]
        cx, cy = f.GetCenter().x, f.GetCenter().y
        fertig = False
        for groesse in (1.0, 0.8):
            t.SetTextSize(pcbnew.VECTOR2I(mm(groesse), mm(groesse)))
            t.SetTextThickness(mm(0.15))
            t.SetTextAngleDegrees(0)
            fp_dreh = fp.GetOrientationDegrees()
            t.SetTextAngleDegrees(0)  # absolut waagrecht
            t.SetHorizJustify(pcbnew.GR_TEXT_H_ALIGN_CENTER)
            t.SetVertJustify(pcbnew.GR_TEXT_V_ALIGN_CENTER)
            t.SetPosition(pcbnew.VECTOR2I(cx, cy))
            tb = t.GetBoundingBox()
            w, h = tb.GetWidth(), tb.GetHeight()
            spalt = mm(0.15)
            kand = []
            for extra in (0, mm(0.6), mm(1.4)):
                kand += [
                    (cx, f.GetY() - spalt - extra - h // 2), (cx, f.GetBottom() + spalt + extra + h // 2),
                    (f.GetX() - spalt - extra - w // 2, cy), (f.GetRight() + spalt + extra + w // 2, cy),
                    (f.GetX() - spalt - extra - w // 2, f.GetY() - h // 2), (f.GetRight() + spalt + extra + w // 2, f.GetY() - h // 2),
                    (f.GetX() - spalt - extra - w // 2, f.GetBottom() + h // 2), (f.GetRight() + spalt + extra + w // 2, f.GetBottom() + h // 2),
                ]
            innen = []
            if fp.GetReference()[0] in 'JU' and f.GetWidth() > mm(8):
                # große Teile: notfalls auf dem eigenen Körper (Rand oben/unten oder Mitte), aber nicht auf Pads
                innen = [(cx, f.GetY() + mm(0.4) + h // 2), (cx, f.GetBottom() - mm(0.4) - h // 2), (cx, cy)]
            for x, y in kand + innen:
                t.SetPosition(pcbnew.VECTOR2I(int(x), int(y)))
                bb = box(t.GetBoundingBox(), 0.05)
                eigene = f if (x, y) in innen else None
                if frei(bb, eigene):
                    gesetzt.append(bb)
                    fertig = True
                    break
            if fertig:
                break
        # weitere Versuche (0,8 mm): senkrecht neben dem Bauteil, dann auch über fremden Courtyards (nie über Pads)
        for weich in (False, True):
            for winkel in (90, 0):
                if fertig:
                    break
                t.SetTextAngleDegrees(winkel)
                tb = t.GetBoundingBox()
                w, h = tb.GetWidth(), tb.GetHeight()
                for extra in (0, mm(0.5), mm(1.0)):
                    for x, y in ((f.GetX() - mm(0.15) - extra - w // 2, cy), (f.GetRight() + mm(0.15) + extra + w // 2, cy),
                                 (cx, f.GetY() - mm(0.15) - extra - h // 2), (cx, f.GetBottom() + mm(0.15) + extra + h // 2)):
                        t.SetPosition(pcbnew.VECTOR2I(int(x), int(y)))
                        bb = box(t.GetBoundingBox(), 0.05)
                        if frei(bb, None, weich):
                            gesetzt.append(bb)
                            fertig = True
                            break
                    if fertig:
                        break
        if not fertig:
            t.SetLayer(pcbnew.F_Fab)
            ohne.append(fp.GetReference())
    return ohne


def main(pfad=PCB):
    import pcbnew
    mm = pcbnew.FromMM
    b = pcbnew.LoadBoard(pfad)
    gnd = b.FindNet('GND')

    # 1) Zonen: SMD voll, THT Wärmefalle
    for z in b.Zones():
        if not z.GetIsRuleArea() and z.GetNetname() == 'GND':
            z.SetPadConnection(pcbnew.ZONE_CONNECTION_THT_THERMAL)

    # GND-Durchsteckpads (Pico, Klemmen, Stiftleiste) voll anbinden: Wärmefallen-Stege werden dort oft von
    # Leiterbahnen blockiert ("starved thermal"); beim Löten etwas mehr Hitze nötig
    for fp in b.GetFootprints():
        for p in fp.Pads():
            if p.GetNetCode() == gnd.GetNetCode() and p.GetDrillSizeX() > 0:
                p.SetLocalZoneConnection(pcbnew.ZONE_CONNECTION_FULL)

    # Vias aus entwurf.VIAS kommen über Specctra mit der Bohrung der Netzklasse (0,4 mm) zurück: Restring prüfen
    for t in b.GetTracks():
        if t.GetClass() == 'PCB_VIA' and (t.GetWidth(pcbnew.F_Cu) - t.GetDrillValue()) < mm(0.25):
            t.SetDrill(mm(VIA_BOHR))

    # 2) Brücken
    for ref, a, c in BRUECKEN:
        fp = b.FindFootprintByReference(ref)
        pa, pc = fp.FindPadByNumber(a), fp.FindPadByNumber(c)
        ziel = {tuple(pa.GetPosition()), tuple(pc.GetPosition())}
        if any(t.GetClass() == 'PCB_TRACK' and {tuple(t.GetStart()), tuple(t.GetEnd())} == ziel for t in b.GetTracks()):
            continue
        t = pcbnew.PCB_TRACK(b)
        t.SetStart(pa.GetPosition())
        t.SetEnd(pc.GetPosition())
        t.SetWidth(mm(0.25))
        t.SetLayer(pcbnew.F_Cu)
        t.SetNet(pa.GetNet())
        b.Add(t)

    # 3) Halsstellen
    for t in b.GetTracks():
        if t.GetClass() == 'PCB_TRACK' and t.GetWidth() < mm(MIN_BREITE):
            t.SetWidth(mm(MIN_BREITE))

    # 4) GND-Vias
    umriss = b.GetBoardEdgesBoundingBox()
    x0, y0 = umriss.GetX() + mm(RAND), umriss.GetY() + mm(RAND)
    x1, y1 = umriss.GetRight() - mm(RAND), umriss.GetBottom() - mm(RAND)
    sperr = [z for fp in b.GetFootprints() for z in fp.Zones() if z.GetIsRuleArea()] + \
            [z for z in b.Zones() if z.GetIsRuleArea()]

    hindernisse = []  # (Form, Lagen-Set, Netzcode)
    for fp in b.GetFootprints():
        for p in fp.Pads():
            for lage in (pcbnew.F_Cu, pcbnew.B_Cu):
                if p.IsOnLayer(lage) or p.GetDrillSizeX() > 0:
                    # GND-SMD-Pads zählen wie Löcher (keine Via im Pad: Lot würde abfließen)
                    hindernisse.append((p.GetEffectiveShape(lage), p.GetNetCode(), True))
    for t in b.GetTracks():
        hindernisse.append((t.GetEffectiveShape(), t.GetNetCode(), t.GetClass() == 'PCB_VIA'))

    gesetzt = []

    def frei(pos, gleiches_netz_ok=True):
        if not (x0 <= pos.x <= x1 and y0 <= pos.y <= y1):
            return False
        for z in sperr:
            if z.Outline().Collide(pos, mm(VIA_D / 2 + ABSTAND)):
                return False
        kreis = pcbnew.SHAPE_CIRCLE(pos, mm(VIA_D / 2))
        for form, netz, loch in hindernisse:
            # andere Netze: Kupferabstand; gleiches Netz: nur Loch-zu-Loch/Überlappung vermeiden
            if netz == gnd.GetNetCode() and gleiches_netz_ok and not loch:
                continue
            abst = mm(ABSTAND) if netz != gnd.GetNetCode() else mm(0.3)
            if form.Collide(kreis, abst):
                return False
        for q in gesetzt:
            if (q - pos).EuclideanNorm() < mm(VIA_D + 0.6):
                return False
        return True

    def via(pos):
        v = pcbnew.PCB_VIA(b)
        v.SetPosition(pos)
        v.SetWidth(mm(VIA_D))
        v.SetDrill(mm(VIA_BOHR))
        v.SetNet(gnd)
        b.Add(v)
        gesetzt.append(pos)
        hindernisse.append((v.GetEffectiveShape(), gnd.GetNetCode(), True))

    # a) an GND-SMD-Pads: Via mit kurzem Stich
    n_pad = 0
    for fp in b.GetFootprints():
        for p in fp.Pads():
            if p.GetNetCode() != gnd.GetNetCode() or p.GetDrillSizeX() > 0 or not p.IsOnLayer(pcbnew.F_Cu):
                continue
            c = p.GetPosition()
            gross = max(p.GetSize().x, p.GetSize().y) / 2
            for r in (gross + mm(0.6), gross + mm(0.9), gross + mm(1.3), gross + mm(1.8), gross + mm(2.5), gross + mm(3.2)):
                ok = False
                for w in range(0, 360, 15):
                    pos = pcbnew.VECTOR2I(int(c.x + r * math.cos(math.radians(w))), int(c.y + r * math.sin(math.radians(w))))
                    if not frei(pos):
                        continue
                    stich = pcbnew.PCB_TRACK(b)
                    stich.SetStart(c)
                    stich.SetEnd(pos)
                    stich.SetWidth(mm(0.3))
                    stich.SetLayer(pcbnew.F_Cu)
                    stich.SetNet(gnd)
                    seg = stich.GetEffectiveShape()
                    if any(netz != gnd.GetNetCode() and form.Collide(seg, mm(ABSTAND)) for form, netz, _ in hindernisse):
                        continue
                    b.Add(stich)
                    via(pos)
                    n_pad += 1
                    ok = True
                    break
                if ok:
                    break

    # b) Raster
    n_raster = 0
    y = y0
    while y <= y1:
        x = x0
        while x <= x1:
            pos = pcbnew.VECTOR2I(int(x), int(y))
            if frei(pos):
                via(pos)
                n_raster += 1
            x += mm(RASTER)
        y += mm(RASTER)

    # c) Inseln der GND-Flächen ohne Via: im Inneren eine Via setzen
    b.BuildConnectivity()
    pcbnew.ZONE_FILLER(b).Fill(b.Zones())
    n_insel = 0
    gnd_punkte = [t.GetPosition() for t in b.GetTracks() if t.GetClass() == 'PCB_VIA' and t.GetNetCode() == gnd.GetNetCode()]
    gnd_punkte += [p.GetPosition() for fp in b.GetFootprints() for p in fp.Pads()
                   if p.GetNetCode() == gnd.GetNetCode() and p.GetDrillSizeX() > 0]
    for z in b.Zones():
        if z.GetIsRuleArea() or z.GetNetCode() != gnd.GetNetCode():
            continue
        lage = z.GetLayer()
        flaeche = z.GetFilledPolysList(lage)
        for i in range(flaeche.OutlineCount()):
            if any(flaeche.Contains(q, i) for q in gnd_punkte):
                continue
            bb = flaeche.Outline(i).BBox()
            fertig = False
            yy = bb.GetY() + mm(0.5)
            while yy < bb.GetBottom() and not fertig:
                xx = bb.GetX() + mm(0.5)
                while xx < bb.GetRight() and not fertig:
                    pos = pcbnew.VECTOR2I(int(xx), int(yy))
                    rand_ok = flaeche.Contains(pos, i) and not flaeche.Outline(i).PointOnEdge(pos, mm(VIA_D / 2 + 0.1))
                    if rand_ok and frei(pos):
                        via(pos)
                        gnd_punkte.append(pos)
                        n_insel += 1
                        fertig = True
                    xx += mm(0.25)
                yy += mm(0.25)

    ohne = beschriften(b)
    b.BuildConnectivity()
    pcbnew.ZONE_FILLER(b).Fill(b.Zones())
    pcbnew.SaveBoard(pfad, b)
    print('Beschriftung ohne Platz (nur Fab-Lage):', ', '.join(ohne) or '-')
    print(f'GND-Vias: {n_pad} an Pads, {n_raster} im Raster, {n_insel} in Inseln')


if __name__ == '__main__':
    import sys
    if '--nur-beschriftung' in sys.argv:
        import pcbnew
        _b = pcbnew.LoadBoard(PCB)
        print('ohne Platz:', ', '.join(beschriften(_b)) or '-')
        pcbnew.SaveBoard(PCB, _b)
    else:
        main()
