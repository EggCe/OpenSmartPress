#!/usr/bin/env python3
"""
steifigkeit_pruefen.py - Steifigkeitsprüfung der Presse bis zu einer Zielkraft (Standard 20 kg)

Belastet die Wägezelle über den Antrieb schrittweise bis zur Zielkraft und entlastet sie wieder.
An jedem Punkt steht der Antrieb, die Kraft wird gemittelt (CSV-Rohwerte, Umrechnung aus #CFG).
Ergebnis: Kraft-Weg-Kurve (Be- und Entlastung), Steifigkeit (Ausgleichsgerade), Linearität,
Hysterese, Nullpunktrückkehr. Optional als CSV und Diagramm.

Ablauf:
  1. Hub kalibrieren ('mot kal'), falls noch nicht geschehen oder mit --kal erzwungen
     (Werkzeug auf der Zelle, OHNE Werkstück).
  2. 'mp fmax' vorübergehend auf Zielkraft + Reserve: die Firmware stoppt jede Abwärtsfahrt
     sofort bei dieser Kraft (harte Grenze, unabhängig vom Skript).
  3. Auf --abstand mm über den Werkzeug-Endpunkt fahren, Nullkraft messen.
  4. Belasten: kleine Schritte bis zum Kontakt, danach Schrittweite aus der gemessenen
     Steifigkeit (ca. --punkte Punkte bis zur Zielkraft).
  5. Entlasten mit denselben Schritten zurück, dann zurück zur Ausgangsposition.
  6. fmax und Ausgabemodus werden immer wiederhergestellt (nicht gespeichert, kein 's').

Abbruch: Strg+C (sendet 'x', fährt entlastet nach oben) oder STOPP-Taster.

Benötigt:  pip install pyserial numpy        (matplotlib nur für --plot)

Aufruf:    python tools/steifigkeit_pruefen.py
           python tools/steifigkeit_pruefen.py --port COM5 --ziel 20000 --punkte 20 --csv steif.csv --plot
"""
import argparse
import queue
import re
import sys
import threading
import time

import numpy as np
import serial
import serial.tools.list_ports

CSV_ZEILE = re.compile(rb"^(\d+),(\d+),(-?\d+)\r?$")
FAHRT_ENDE = re.compile(r"Antrieb: Fahrt beendet \((.*)\), Position (-?[\d.]+) mm")
FEHLER = re.compile(r"Antrieb faehrt|Aufruf:|nicht eingerichtet|ADC misst nicht|nicht kalibriert|Datenrate unter|"
                    r"laeuft ein Auftrag|meldet Alarm|Weg ist 0|SENSORFEHLER|Ungueltig")


class Abbruch(Exception):
    pass


def finde_port():
    for p in serial.tools.list_ports.comports():
        if p.vid == 0x2E8A:                                     # Raspberry Pi (Pico)
            return p.device
    ports = serial.tools.list_ports.comports()
    return ports[0].device if ports else None


# ---------------------------------------------------------------------------
# Verbindung: Lesethread trennt CSV-Rohwerte und Meldungen
# ---------------------------------------------------------------------------
class Waegezelle:
    def __init__(self, port, ausfuehrlich=False):
        self.ser = serial.Serial(port, 115200, timeout=0.1)
        self.ausfuehrlich = ausfuehrlich
        self.meldungen = queue.Queue()
        self.proben = []                                        # Rohwerte (Counts) seit letztem leeren()
        self.sperre = threading.Lock()
        self.laeuft = True
        self.faden = threading.Thread(target=self._lesen, daemon=True)
        self.faden.start()

    def _lesen(self):
        rest = b""
        while self.laeuft:
            try:
                neu = self.ser.read(4096)
            except serial.SerialException:
                break
            if not neu:
                continue
            rest += neu
            *zeilen, rest = rest.split(b"\n")
            for z in zeilen:
                m = CSV_ZEILE.match(z)
                if m:
                    with self.sperre:
                        self.proben.append(int(m.group(3)))
                elif z.startswith(b"#"):
                    text = z.decode("ascii", "replace").rstrip()
                    if self.ausfuehrlich:
                        print("   " + text)
                    self.meldungen.put(text)

    def senden(self, befehl):
        self.ser.write((befehl + "\n").encode("ascii"))

    def meldungen_leeren(self):
        while not self.meldungen.empty():
            self.meldungen.get_nowait()

    def warten(self, muster, timeout, fehler=FEHLER):
        """Wartet auf eine Meldung, die 'muster' erfüllt; liefert das Match."""
        ende = time.time() + timeout
        while time.time() < ende:
            try:
                z = self.meldungen.get(timeout=0.1)
            except queue.Empty:
                continue
            m = re.search(muster, z)
            if m:
                return m
            if fehler is not None and fehler.search(z):
                raise Abbruch(f"Firmware meldet: {z}")
        raise Abbruch(f"Zeitüberschreitung ({timeout:.0f} s) beim Warten auf '{muster}'")

    def abfragen(self, befehl, ende_muster, timeout=3.0):
        """Sendet einen Befehl und sammelt alle Meldungen bis 'ende_muster'."""
        self.meldungen_leeren()
        self.senden(befehl)
        gesammelt = []
        stop = time.time() + timeout
        while time.time() < stop:
            try:
                z = self.meldungen.get(timeout=0.1)
            except queue.Empty:
                continue
            gesammelt.append(z)
            if re.search(ende_muster, z):
                return gesammelt
        raise Abbruch(f"Keine Antwort auf '{befehl}'")

    def leeren(self):
        with self.sperre:
            self.proben = []

    def roh_holen(self):
        with self.sperre:
            p, self.proben = self.proben, []
        return np.array(p, dtype=np.float64)

    def schliessen(self):
        self.laeuft = False
        self.faden.join(timeout=1.0)
        self.ser.close()


# ---------------------------------------------------------------------------
# Prüfung
# ---------------------------------------------------------------------------
class Pruefung:
    def __init__(self, wz, args):
        self.wz = wz
        self.a = args
        self.punkte = []                                        # (phase, pos_mm, kraft_g, streuung_g)
        self.fmax_alt = None
        self.modus_alt = None
        self.belastet = False

    # --- Firmware-Zustand lesen ---------------------------------------------
    def cfg_lesen(self):
        z = self.wz.abfragen("cfg", r"^#CFG ")[-1]
        werte = dict(kv.split("=", 1) for kv in z[5:].split())
        self.tara = float(werte["tara"])
        self.faktor = float(werte["faktor"])
        self.rate = float(werte["rate"])
        self.modus_alt = int(werte["modus"])
        if werte.get("kalibriert") != "1":
            raise Abbruch("Waegezelle nicht kalibriert ('t', 'k <g>', 's') - Kraftwerte waeren falsch.")

    def mp_lesen(self):
        zeilen = self.wz.abfragen("mp", r"^#\s+vrueck\s")
        time.sleep(0.2)                                         # Schrittfrequenz-Zeile kommt noch nach
        while not self.wz.meldungen.empty():
            zeilen.append(self.wz.meldungen.get_nowait())
        p = {}
        for z in zeilen:
            m = re.match(r"^#\s+(\w+)\s+(-?[\d.]+)\s", z)
            if m:
                p[m.group(1)] = float(m.group(2))
        for k in ("spmm", "fmax", "kontakt", "hub"):
            if k not in p:
                raise Abbruch(f"Parameter '{k}' nicht in der 'mp'-Ausgabe gefunden.")
        if p["spmm"] <= 0:
            raise Abbruch("Antrieb nicht eingerichtet ('mp spmm').")
        self.spmm, self.fmax_alt, self.kontakt, self.hub = p["spmm"], p["fmax"], p["kontakt"], p["hub"]

    def status(self):
        zeilen = self.wz.abfragen("mot", r"^# Parameter mit 'mp'")
        pos, ref, zustand = None, False, ""
        for z in zeilen:
            m = re.search(r"Position:\s+(-?[\d.]+) mm \((-?\d+) Schritte\)", z)
            if m:
                pos = int(m.group(2))
                ref = "ab Werkzeug-Endpunkt" in z
            m = re.search(r"Zustand:\s+(.*)", z)
            if m:
                zustand = m.group(1)
            if "SENSORFEHLER" in z:
                raise Abbruch(z)
        if pos is None:
            raise Abbruch("Position nicht lesbar ('mot').")
        return pos, ref, zustand

    # --- Bewegen und Messen -------------------------------------------------
    def fahren(self, schritte, timeout=60.0):
        """Fährt relativ (+ = ab); liefert (Stoppgrund, Position in mm)."""
        if schritte == 0:
            return "Ziel erreicht", None
        self.wz.meldungen_leeren()
        self.wz.senden(f"mot s {schritte}")
        m = self.wz.warten(FAHRT_ENDE.pattern, timeout)
        return m.group(1), float(m.group(2))

    def kraft(self):
        """Kraft in g (Mittel) und Streuung nach Beruhigungszeit."""
        time.sleep(self.a.beruhigen)
        self.wz.leeren()
        time.sleep(self.a.messdauer)
        roh = self.wz.roh_holen()
        if len(roh) < 5:
            raise Abbruch("Keine Messwerte - CSV-Ausgabe ('m 2') laeuft nicht?")
        g = (roh - self.tara) / self.faktor
        return float(g.mean()), float(g.std(ddof=1))

    def punkt(self, phase, pos_mm, f0):
        f, s = self.kraft()
        f -= f0
        self.punkte.append((phase, pos_mm, f, s))
        print(f"  {phase:9s} {pos_mm:9.4f} mm  {f / 1000:8.3f} kg  (+-{s:.1f} g)")
        return f

    # --- Ablauf ---------------------------------------------------------------
    def ausfuehren(self):
        a = self.a
        self.cfg_lesen()
        self.mp_lesen()
        pos, ref, zustand = self.status()
        print(f"# Antrieb: {zustand}, Position {pos / self.spmm:.3f} mm, "
              f"{'kalibriert' if ref else 'Hub NICHT kalibriert'}; {self.spmm:g} Schritte/mm, "
              f"Rate {self.rate:g} SPS")

        if not ref or a.kal:
            if not a.ja:
                antw = input("Hub kalibrieren ('mot kal'): Werkzeug ueber der Zelle, KEIN Werkstueck? [j/N] ")
                if antw.strip().lower() not in ("j", "ja", "y", "yes"):
                    raise Abbruch("Abgebrochen.")
            print("# Hub wird kalibriert ...")
            self.wz.meldungen_leeren()
            self.wz.senden("mot kal")
            self.wz.warten(r"Endpunkt-Kalibrierung fertig", 120.0,
                           fehler=re.compile(r"Endpunkt-Kalibrierung abgebrochen|Antrieb faehrt|nicht eingerichtet"))
            self.wz.warten(r"^# =+$", 10.0)
            pos, ref, _ = self.status()
            if not ref:
                raise Abbruch("Nach der Kalibrierung kein Bezug zum Werkzeug-Endpunkt.")
        start_pos = pos

        ziel = a.ziel
        grenze = min(ziel * (1.0 + a.reserve / 100.0), 50000.0)
        self.wz.abfragen(f"mp fmax {grenze:.0f}", r"fmax = |Ungueltig|Antrieb faehrt")
        print(f"# Abschaltgrenze der Firmware voruebergehend: fmax = {grenze / 1000:.2f} kg")

        # Ausgangspunkt über dem Kontakt
        null_pos = -int(round(a.abstand * self.spmm))
        grund, _ = self.fahren(null_pos - pos)
        if grund != "Ziel erreicht":
            raise Abbruch(f"Anfahrt zum Ausgangspunkt: {grund}")
        self.wz.senden("m 2")
        time.sleep(0.3)
        f0, s0 = self.kraft()
        print(f"# Nullkraft bei {null_pos / self.spmm:.3f} mm: {f0:.1f} g (+-{s0:.1f} g), alle Kraefte relativ dazu")
        self.punkte.append(("null", null_pos / self.spmm, 0.0, s0))
        self.belastet = True

        # Belasten
        print(f"# Belasten bis {ziel / 1000:.2f} kg ...")
        min_schritt = max(1, int(round(a.feinschritt * self.spmm)))
        max_schritt = max(min_schritt, int(round(a.max_schritt * self.spmm)))
        max_tief = int(round(a.max_weg * self.spmm))
        schritte_liste = []
        pos = null_pos
        f_alt, pos_alt, f = 0.0, pos, 0.0
        schritt = min_schritt
        while True:
            if pos + schritt > max_tief:
                raise Abbruch(f"Zielkraft nach {a.max_weg} mm unter dem Werkzeug-Endpunkt nicht erreicht "
                              f"(--max-weg). Letzte Kraft {f / 1000:.2f} kg.")
            grund, _ = self.fahren(schritt)
            # Position in Schritten fuehren: die Meldung hat nur 3 Nachkommastellen
            neu = pos + schritt if grund == "Ziel erreicht" else self.status()[0]
            schritte_liste.append(neu - pos)
            pos = neu
            f = self.punkt("belasten", pos / self.spmm, f0)
            if grund == "Maximalkraft erreicht" or f >= ziel:
                break
            if grund != "Ziel erreicht":
                raise Abbruch(f"Fahrt gestoppt: {grund}")
            # Schrittweite aus der letzten Steigung (g pro Schritt)
            if f > self.kontakt and f_alt > self.kontakt and pos > pos_alt:
                k = (f - f_alt) / (pos - pos_alt)
                if k > 0:
                    soll = ziel / a.punkte
                    rest = ziel - f
                    schritt = int(round(min(soll, rest * 1.02) / k))
                    schritt = max(min_schritt, min(max_schritt, schritt, int(np.ceil(rest / k)) + 1))
            f_alt, pos_alt = f, pos
        f_spitze = f
        if f_spitze < ziel * 0.98:
            print(f"# Hinweis: Fahrt bei {f_spitze / 1000:.2f} kg gestoppt (unter dem Ziel).")

        # Entlasten mit denselben Schritten
        print("# Entlasten ...")
        for n in reversed(schritte_liste):
            grund, _ = self.fahren(-n)
            if grund != "Ziel erreicht":
                raise Abbruch(f"Rueckfahrt gestoppt: {grund}")
            pos -= n
            if self.punkt("entlasten", pos / self.spmm, f0) < self.kontakt:
                break                                           # frei: Rest in einem Zug
        if pos != null_pos:
            self.fahren(null_pos - pos)
            pos = null_pos
            self.punkt("entlasten", pos / self.spmm, f0)
        f_end = self.punkte[-1][2]
        self.belastet = False

        # zurück zur Ausgangsposition
        self.fahren(start_pos - pos)
        return f0, f_end

    def aufraeumen(self):
        wz = self.wz
        try:
            if self.belastet:
                wz.senden("x")
                time.sleep(0.3)
                print(f"# Entlaste: {self.a.abstand + 0.5:.2f} mm nach oben ...")
                wz.meldungen_leeren()
                wz.senden(f"mot auf {self.a.abstand + 0.5:.2f}")
                try:
                    wz.warten(FAHRT_ENDE.pattern, 30.0, fehler=None)
                except Abbruch:
                    print("# WARNUNG: Entlastung nicht bestaetigt - Antrieb pruefen ('mot auf <mm>')!")
            if self.fmax_alt is not None:
                wz.abfragen(f"mp fmax {self.fmax_alt:.0f}", r"fmax = |Ungueltig|Antrieb faehrt")
                print(f"# fmax wiederhergestellt: {self.fmax_alt / 1000:.2f} kg")
            if self.modus_alt is not None:
                wz.senden(f"m {self.modus_alt}")
        except Exception as e:                                  # Aufräumen darf nicht verdecken
            print(f"# WARNUNG beim Aufraeumen: {e}")


# ---------------------------------------------------------------------------
# Auswertung
# ---------------------------------------------------------------------------
def auswerten(punkte, ziel, f_end, args):
    be = np.array([(p, f) for ph, p, f, _ in punkte if ph == "belasten"])
    ent = np.array([(p, f) for ph, p, f, _ in punkte if ph == "entlasten"])
    if len(be) < 3:
        print("# Zu wenige Messpunkte fuer eine Auswertung.")
        return False, None
    f_spitze = be[:, 1].max()
    ergebnis_ok = f_spitze >= 0.98 * ziel

    # Ausgleichsgerade über den tragenden Bereich (ab --fit-ab % der Spitzenkraft)
    sel = be[be[:, 1] >= f_spitze * args.fit_ab / 100.0]
    if len(sel) < 3:
        sel = be[-3:]
    k, b = np.polyfit(sel[:, 0], sel[:, 1], 1)                 # g/mm
    rest = sel[:, 1] - (k * sel[:, 0] + b)
    ss = np.sum((sel[:, 1] - sel[:, 1].mean()) ** 2)
    r2 = 1.0 - np.sum(rest ** 2) / ss if ss > 0 else 1.0
    lin = np.abs(rest).max() / f_spitze * 100.0

    x0 = -b / k                                                 # Schnittpunkt der Geraden mit F = 0
    tiefe = be[np.argmax(be[:, 1])][0]

    # Hysterese: Entlastungskraft gegen interpolierte Belastungskraft am gleichen Weg
    hyst = 0.0
    if len(ent) >= 2:
        reihen = np.argsort(be[:, 0])
        bx, bf = be[reihen, 0], be[reihen, 1]
        innen = (ent[:, 0] >= bx.min()) & (ent[:, 0] <= bx.max())
        if innen.any():
            diff = np.interp(ent[innen, 0], bx, bf) - ent[innen, 1]
            hyst = np.abs(diff).max() / f_spitze * 100.0

    print()
    print("# ================ Steifigkeitspruefung ================")
    print(f"# Spitzenkraft:          {f_spitze / 1000:8.3f} kg  (Ziel {ziel / 1000:.2f} kg)"
          f"{'' if ergebnis_ok else '  -> NICHT erreicht'}")
    print(f"# Weg bei Spitzenkraft:  {tiefe:8.4f} mm ab Werkzeug-Endpunkt")
    print(f"# Steifigkeit:           {k / 1000:8.2f} kg/mm  (Ausgleichsgerade ab {args.fit_ab:.0f} % F, "
          f"{len(sel)} Punkte, R^2 = {r2:.5f})")
    print(f"# Geraden-Nullpunkt:     {x0:8.4f} mm  (wo die Gerade F = 0 schneidet)")
    print(f"# Linearitaet:           {lin:8.2f} %  der Spitzenkraft (max. Abweichung von der Geraden)")
    print(f"# Hysterese:             {hyst:8.2f} %  der Spitzenkraft (Be- gegen Entlastung)")
    print(f"# Nullpunktrueckkehr:    {f_end:8.1f} g  nach dem Entlasten")

    pruefungen = [("Zielkraft erreicht", ergebnis_ok)]
    if args.k_min is not None:
        pruefungen.append((f"Steifigkeit >= {args.k_min} kg/mm", k / 1000 >= args.k_min))
    if args.k_max is not None:
        pruefungen.append((f"Steifigkeit <= {args.k_max} kg/mm", k / 1000 <= args.k_max))
    if args.lin_max is not None:
        pruefungen.append((f"Linearitaet <= {args.lin_max} %", lin <= args.lin_max))
    if args.hyst_max is not None:
        pruefungen.append((f"Hysterese <= {args.hyst_max} %", hyst <= args.hyst_max))
    if args.null_max is not None:
        pruefungen.append((f"|Nullpunktrueckkehr| <= {args.null_max} g", abs(f_end) <= args.null_max))
    alle = all(ok for _, ok in pruefungen)
    for name, ok in pruefungen:
        print(f"#   [{'OK  ' if ok else 'FEHL'}] {name}")
    print(f"# Ergebnis: {'BESTANDEN' if alle else 'NICHT BESTANDEN'}")
    print("# ======================================================")
    return alle, (k, b, sel)


def csv_schreiben(pfad, punkte):
    with open(pfad, "w", encoding="utf-8") as f:
        f.write("phase,weg_mm,kraft_g,streuung_g\n")
        for ph, p, kr, s in punkte:
            f.write(f"{ph},{p:.5f},{kr:.2f},{s:.2f}\n")
    print(f"# Messpunkte gespeichert: {pfad}")


def zeichnen(punkte, gerade):
    try:
        import matplotlib.pyplot as plt
    except ImportError:
        print("# matplotlib fehlt (pip install matplotlib) - kein Diagramm.")
        return
    k, b, sel = gerade
    fig, ax = plt.subplots(figsize=(8, 5))
    for phase, farbe in (("belasten", "tab:blue"), ("entlasten", "tab:orange")):
        d = np.array([(p, f) for ph, p, f, _ in punkte if ph == phase])
        if len(d):
            ax.plot(d[:, 0], d[:, 1] / 1000, "o-", color=farbe, ms=4, label=phase.capitalize())
    x = np.linspace(sel[:, 0].min(), sel[:, 0].max(), 2)
    ax.plot(x, (k * x + b) / 1000, "k--", lw=1, label=f"Gerade {k / 1000:.1f} kg/mm")
    ax.set_xlabel("Weg ab Werkzeug-Endpunkt [mm]")
    ax.set_ylabel("Kraft [kg]")
    ax.grid(alpha=0.3)
    ax.legend()
    ax.set_title("Steifigkeitspruefung")
    plt.tight_layout()
    plt.show()


def main():
    ap = argparse.ArgumentParser(description="Steifigkeitspruefung der Presse bis zur Zielkraft (Standard 20 kg).")
    ap.add_argument("--port", help="serieller Port (Standard: Pico automatisch suchen)")
    ap.add_argument("--ziel", type=float, default=20000.0, help="Zielkraft in g (Standard 20000)")
    ap.add_argument("--reserve", type=float, default=10.0,
                    help="Abschaltgrenze fmax = Ziel + Reserve in %% (Standard 10)")
    ap.add_argument("--punkte", type=int, default=20, help="ungefaehre Anzahl Messpunkte bis zum Ziel (Standard 20)")
    ap.add_argument("--abstand", type=float, default=0.1,
                    help="Ausgangspunkt in mm ueber dem Werkzeug-Endpunkt (Standard 0.1)")
    ap.add_argument("--feinschritt", type=float, default=0.005, help="Schrittweite bis zum Kontakt in mm (Standard 0.005)")
    ap.add_argument("--max-schritt", type=float, default=0.1, help="groesste Schrittweite in mm (Standard 0.1)")
    ap.add_argument("--max-weg", type=float, default=3.0,
                    help="hoechstens so viele mm unter den Werkzeug-Endpunkt (Standard 3)")
    ap.add_argument("--beruhigen", type=float, default=0.5, help="Wartezeit nach jedem Schritt in s (Standard 0.5)")
    ap.add_argument("--messdauer", type=float, default=0.5, help="Mittelungsdauer je Punkt in s (Standard 0.5)")
    ap.add_argument("--fit-ab", type=float, default=20.0,
                    help="Ausgleichsgerade ab diesem Anteil der Spitzenkraft in %% (Standard 20)")
    ap.add_argument("--k-min", type=float, help="Grenzwert: Steifigkeit mindestens [kg/mm]")
    ap.add_argument("--k-max", type=float, help="Grenzwert: Steifigkeit hoechstens [kg/mm]")
    ap.add_argument("--lin-max", type=float, help="Grenzwert: Linearitaet hoechstens [%%]")
    ap.add_argument("--hyst-max", type=float, help="Grenzwert: Hysterese hoechstens [%%]")
    ap.add_argument("--null-max", type=float, help="Grenzwert: Nullpunktrueckkehr hoechstens [g]")
    ap.add_argument("--kal", action="store_true", help="Hub immer neu kalibrieren ('mot kal')")
    ap.add_argument("--ja", action="store_true", help="keine Rueckfrage vor 'mot kal'")
    ap.add_argument("--csv", help="Messpunkte in diese CSV-Datei schreiben")
    ap.add_argument("--plot", action="store_true", help="Kraft-Weg-Diagramm anzeigen (matplotlib)")
    ap.add_argument("-v", "--ausfuehrlich", action="store_true", help="alle Meldungen der Firmware anzeigen")
    args = ap.parse_args()

    if not 100.0 <= args.ziel <= 50000.0:
        ap.error("--ziel muss zwischen 100 und 50000 g liegen")
    if args.punkte < 3:
        ap.error("--punkte mindestens 3")

    port = args.port or finde_port()
    if not port:
        print("Kein serieller Port gefunden (--port angeben).")
        return 2
    print(f"# Verbinde mit {port} ...")
    wz = Waegezelle(port, args.ausfuehrlich)
    time.sleep(0.5)
    wz.senden("m 0")
    time.sleep(0.3)
    pr = Pruefung(wz, args)
    code = 1
    try:
        f0, f_end = pr.ausfuehren()
        pr.aufraeumen()
        ok, gerade = auswerten(pr.punkte, args.ziel, f_end, args)
        if args.csv:
            csv_schreiben(args.csv, pr.punkte)
        if args.plot and gerade:
            zeichnen(pr.punkte, gerade)
        code = 0 if ok else 1
    except KeyboardInterrupt:
        print("\n# Abbruch durch Benutzer.")
        pr.aufraeumen()
    except Abbruch as e:
        print(f"# ABBRUCH: {e}")
        pr.aufraeumen()
    finally:
        wz.schliessen()
    return code


if __name__ == "__main__":
    sys.exit(main())
