"""Routet steuerplatine.kicad_pcb mit Freerouting (Specctra DSN/SES).

Benötigt Freerouting 2.5 (https://github.com/freerouting/freerouting/releases) und Java 25.
Danach läuft nachbearbeiten.py (GND-Vias, Brücken, Mindestbreiten).

Aufruf mit dem Python von KiCad:
    "C:/Program Files/KiCad/10.0/bin/python.exe" pcb/werkzeug/routen.py --jar <freerouting.jar> [--java <java.exe>]
        [--durchgaenge 100] [--behalten]

Ohne --behalten werden vorhandene Leiterbahnen und Vias vorher entfernt (Neu-Routing nach platine_erzeugen.py).
Mit --behalten bleiben von Hand verlegte Bahnen stehen und werden in der DSN als fest ("fix") exportiert.
"""
import argparse
import os
import subprocess
import sys

HIER = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HIER)
PCB = os.path.normpath(os.path.join(HIER, '..', 'steuerplatine', 'steuerplatine.kicad_pcb'))


def main():
    import pcbnew
    ap = argparse.ArgumentParser()
    ap.add_argument('--jar', required=True)
    ap.add_argument('--java', default='java')
    ap.add_argument('--durchgaenge', type=int, default=100)
    ap.add_argument('--behalten', action='store_true')
    ap.add_argument('--arbeitsordner', default=os.environ.get('TEMP', HIER))
    a = ap.parse_args()

    b = pcbnew.LoadBoard(PCB)
    if not a.behalten:
        for t in list(b.GetTracks()):
            b.Remove(t)
    dsn = os.path.join(a.arbeitsordner, 'steuerplatine.dsn')
    ses = os.path.join(a.arbeitsordner, 'steuerplatine.ses')
    if os.path.exists(ses):
        os.remove(ses)
    if not pcbnew.ExportSpecctraDSN(b, dsn):
        sys.exit('DSN-Export fehlgeschlagen')
    print('DSN:', dsn, flush=True)

    befehl = [a.java, '-jar', a.jar, '-de', dsn, '-do', ses, '-mp', str(a.durchgaenge), '--gui.enabled=false']
    print(' '.join(befehl), flush=True)
    subprocess.run(befehl, check=False)
    if not os.path.exists(ses):
        sys.exit('Freerouting hat keine SES-Datei geschrieben')

    if not pcbnew.ImportSpecctraSES(b, ses):
        sys.exit('SES-Import fehlgeschlagen')
    b.BuildConnectivity()
    pcbnew.ZONE_FILLER(b).Fill(b.Zones())
    pcbnew.SaveBoard(PCB, b)
    print('geroutet:', PCB)
    import nachbearbeiten
    nachbearbeiten.main(PCB)


if __name__ == '__main__':
    main()
