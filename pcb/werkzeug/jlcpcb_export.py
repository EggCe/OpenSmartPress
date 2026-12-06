"""Fertigungsdaten für JLCPCB: Gerber + Bohrdaten (ZIP), Stückliste (BOM) und Bestückungsdatei (CPL).

    "C:/Program Files/KiCad/10.0/bin/python.exe" pcb/werkzeug/jlcpcb_export.py v1.1

Ausgabe in pcb/steuerplatine/fertigung/<version>/ (neuer Ordner je Version). Freigegebene Fertigungsdaten werden nie
überschrieben: existiert der Ordner schon, bricht das Skript ab. Für einen Probe-Export eine Arbeitsversion wählen
(z. B. v1.1-entwurf) und den Ordner danach löschen, nicht committen. Inhalt:
  steuerplatine_gerber.zip     Kupfer, Lötstopp, Bestückungsdruck, Paste oben, Umriss, Bohrungen
  steuerplatine_bom.csv        Comment, Designator, Footprint, LCSC Part #  (nur Teile mit LCSC-Nummer)
  steuerplatine_cpl.csv        Designator, Mid X, Mid Y, Layer, Rotation    (dieselben Teile)
  von_hand.csv                 alles ohne LCSC-Nummer (THT, Quarz, ...) zum Selbstbestücken
  lose_teile.csv               lose mitzubestellende Teile je Platine (Schraubstecker), entwurf.LOSE_TEILE;
                               nicht in BOM/CPL, damit JLCPCB sie nicht bestücken will

Drehwinkel: KiCad-Winkel + Korrektur je Footprint-Familie (DREH_KORREKTUR). Die Korrekturen sind Erfahrungswerte;
in der Bestückungsvorschau von JLCPCB jede Pin-1-Lage prüfen und hier nachtragen.
"""
import argparse
import csv
import os
import re
import subprocess
import sys
import zipfile
from collections import OrderedDict

HIER = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HIER)
import entwurf  # noqa: E402

KICAD = os.environ.get('KICAD_DIR', 'C:/Program Files/KiCad/10.0')
CLI = KICAD + '/bin/kicad-cli.exe'
PROJ = os.path.normpath(os.path.join(HIER, '..', 'steuerplatine'))
PCB = os.path.join(PROJ, 'steuerplatine.kicad_pcb')
FERTIGUNG = os.path.join(PROJ, 'fertigung')
AUS = None  # fertigung/<version>, in main() gesetzt

GERBER_LAGEN = ['F.Cu', 'B.Cu', 'F.Paste', 'F.SilkS', 'B.SilkS', 'F.Mask', 'B.Mask', 'Edge.Cuts']

DREH_KORREKTUR = [  # (Muster auf den Footprint-Namen, Grad)
    (r'^SOT-223', 180), (r'^SOT-23', 180), (r'^TSOT-23', 180),
    (r'^SOIC-', 270), (r'^SSOP-', 270), (r'^MSOP-', 270),
    # THT (in der JLCPCB-Vorschau 2026-11-24): Stift-/Buchsenleisten liegen dort bei 0° waagrecht. Die Hohlbuchse J1
    # (BarrelJack_Horizontal) und die steckbaren Klemmen J2–J4 von v1.0 (PhoenixContact_MC) brauchen keine Korrektur.
    # v1.1: feste Klemmen KF301-5.0 (eigener Footprint) noch nicht in der Vorschau geprüft
    (r'^PinSocket_1x', 270), (r'^PinHeader_1x', 270),
    # D_SMA, D_SMB, D_SOD-123 und CP_Elec brauchen keine Korrektur: mit +180° lagen D1/D3/D4 und C1 in der
    # JLCPCB-Vorschau verpolt (geprüft 2026-11-24). Auch SOT-23/-6, SOT-223, SOIC, SSOP, MSOP dort geprüft: richtig.
]


# Einzelne Teile, deren JLCPCB-Modell vom Footprint-Muster abweicht (Vorrang vor DREH_KORREKTUR):
# U1 LMR16006XDDCR (C87080, SOT-23-6): vom JLCPCB-Techniker 2026-11-25 auf 0° korrigiert (Punkt = Pin 1 oben links)
DREH_TEIL = {'U1': 0}


def korrektur(fpname, ref=''):
    if ref in DREH_TEIL:
        return DREH_TEIL[ref]
    for muster, grad in DREH_KORREKTUR:
        if re.search(muster, fpname):
            return grad
    return 0


def gerber():
    tmp = os.path.join(AUS, 'gerber')
    os.makedirs(tmp, exist_ok=True)
    for f in os.listdir(tmp):
        os.remove(os.path.join(tmp, f))
    subprocess.run([CLI, 'pcb', 'export', 'gerbers', '--layers', ','.join(GERBER_LAGEN), '--subtract-soldermask',
                    '--no-x2', '-o', tmp, PCB], check=True)
    subprocess.run([CLI, 'pcb', 'export', 'drill', '--format', 'excellon', '--excellon-units', 'mm',
                    '--excellon-zeros-format', 'decimal', '--drill-origin', 'absolute', '--generate-map',
                    '--map-format', 'gerberx2', '-o', tmp + os.sep, PCB], check=True)
    zipname = os.path.join(AUS, 'steuerplatine_gerber.zip')
    with zipfile.ZipFile(zipname, 'w', zipfile.ZIP_DEFLATED) as z:
        for f in sorted(os.listdir(tmp)):
            z.write(os.path.join(tmp, f), f)
    return zipname, sorted(os.listdir(tmp))


def stueckliste_und_cpl():
    import pcbnew
    b = pcbnew.LoadBoard(PCB)
    teile = {t['ref']: t for t in entwurf.TEILE}

    def sortkey(ref):
        m = re.match(r'([A-Z#]+)(\d+)', ref)
        return (m.group(1), int(m.group(2))) if m else (ref, 0)

    bom = OrderedDict()
    cpl, hand = [], []
    for fp in sorted(b.GetFootprints(), key=lambda f: sortkey(f.GetReference())):
        ref = fp.GetReference()
        t = teile.get(ref)
        if t is None or ref.startswith(('H', 'TP', 'FID')):
            continue
        fpname = t['fp'].split(':')[1]
        lcsc = t.get('lcsc', '')
        if not lcsc:
            hand.append((ref, t['wert'], fpname))
            continue
        # eine Zeile je LCSC-Nummer (JLCPCB warnt, wenn mehrere Zeilen auf dasselbe Teil zeigen)
        eintrag = bom.setdefault(lcsc, {'werte': [], 'fp': set(), 'refs': []})
        eintrag['werte'].append(t['wert'])
        eintrag['fp'].add(fpname)
        eintrag['refs'].append(ref)
        pos = fp.GetPosition()
        tht = [p for p in fp.Pads() if p.GetAttribute() == pcbnew.PAD_ATTRIB_PTH]
        if tht:
            # JLCPCB setzt nach Bauteilmitte; bei THT-Footprints liegt der KiCad-Ursprung auf Pin 1
            xs = [p.GetPosition().x for p in tht]
            ys = [p.GetPosition().y for p in tht]
            pos = pcbnew.VECTOR2I((min(xs) + max(xs)) // 2, (min(ys) + max(ys)) // 2)
        rot = (fp.GetOrientationDegrees() + korrektur(fpname, ref)) % 360
        cpl.append((ref, '%.4fmm' % pcbnew.ToMM(pos.x), '%.4fmm' % -pcbnew.ToMM(pos.y),
                    'Top' if fp.GetLayer() == pcbnew.F_Cu else 'Bottom', '%g' % rot))

    with open(os.path.join(AUS, 'steuerplatine_bom.csv'), 'w', newline='', encoding='utf-8') as f:
        w = csv.writer(f)
        w.writerow(['Comment', 'Designator', 'Footprint', 'LCSC Part #'])
        for lcsc, e in bom.items():
            if len(e['fp']) > 1:
                raise RuntimeError(f'{lcsc}: verschiedene Footprints {e["fp"]} ({e["refs"]})')
            wert = max(set(e['werte']), key=lambda v: (e['werte'].count(v), len(v)))
            w.writerow([wert, ','.join(e['refs']), e['fp'].pop(), lcsc])
    with open(os.path.join(AUS, 'steuerplatine_cpl.csv'), 'w', newline='', encoding='utf-8') as f:
        w = csv.writer(f)
        w.writerow(['Designator', 'Mid X', 'Mid Y', 'Layer', 'Rotation'])
        w.writerows(cpl)
    with open(os.path.join(AUS, 'von_hand.csv'), 'w', newline='', encoding='utf-8') as f:
        w = csv.writer(f)
        w.writerow(['Designator', 'Wert', 'Footprint'])
        w.writerows(hand)
    with open(os.path.join(AUS, 'lose_teile.csv'), 'w', newline='', encoding='utf-8') as f:
        w = csv.writer(f)
        w.writerow(['LCSC Part #', 'Quantity', 'Comment', 'Passend zu'])
        w.writerows(entwurf.LOSE_TEILE)
    return len(bom), len(cpl), hand


def main():
    global AUS
    ap = argparse.ArgumentParser(description='JLCPCB-Fertigungsdaten in einen neuen Versionsordner schreiben')
    ap.add_argument('version', help='Platinenversion, z. B. v1.1 (Ordnername unter fertigung/)')
    a = ap.parse_args()
    if not re.fullmatch(r'v\d+\.\d+[\w.-]*', a.version):
        sys.exit(f'Version "{a.version}" ungültig, erwartet z. B. v1.1 oder v1.1-entwurf')
    AUS = os.path.join(FERTIGUNG, a.version)
    if os.path.exists(AUS):
        sys.exit(f'{AUS} existiert schon – freigegebene Fertigungsdaten werden nicht überschrieben. '
                 'Neue Versionsnummer wählen.')
    os.makedirs(AUS)
    zipname, dateien = gerber()
    n_bom, n_cpl, hand = stueckliste_und_cpl()
    print('Gerber-ZIP:', zipname, '(%d Dateien: %s)' % (len(dateien), ', '.join(dateien)))
    print('BOM: %d Positionen, CPL: %d Bauteile' % (n_bom, n_cpl))
    print('von Hand:', ', '.join(f'{r} ({w})' for r, w, _ in hand))
    print('lose:', ', '.join(f'{n}x {nr}' for nr, n, _, _ in entwurf.LOSE_TEILE))


if __name__ == '__main__':
    main()
