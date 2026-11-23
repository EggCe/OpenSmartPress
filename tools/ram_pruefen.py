#!/usr/bin/env python3
"""
ram_pruefen.py - prüft, dass die Interrupt-Routinen der Firmware nichts im Flash aufrufen

Alle Funktionen der Firmware mit __not_in_flash_func (Abschnitte .time_critical.* aus den Objekten des
Sketches) und alles, was sie direkt oder indirekt aufrufen, muss im RAM liegen: ein Sprung in den Flash
(oder in einen "veneer", der dorthin führt) würde im Interrupt auf den mit Kern 0 geteilten Flash-Cache
warten und steht während Flash-Schreibvorgängen ganz. Siehe CLAUDE.md ("Interrupt code lives in RAM").

Aufruf (nach dem Übersetzen mit --build-path <ordner>):
    python tools/ram_pruefen.py <ordner> [--objdump <pfad>]

Ohne --objdump wird arm-none-eabi-objdump im PATH oder im Arduino-Paketordner gesucht.
Rückgabewert 0 = in Ordnung, 1 = Aufruf in den Flash gefunden, 2 = Aufruf-/Dateifehler.
"""
import argparse
import glob
import os
import re
import shutil
import subprocess
import sys

RAM_ANFANG, RAM_ENDE = 0x20000000, 0x20082000       # SRAM 0..9 des RP2350 (520 KB)
FLASH_ANFANG, FLASH_ENDE = 0x10000000, 0x12000000   # XIP-Fenster

# Direkte Sprünge mit Zieladresse: bl, b.w, b<cond>.w, b, b<cond>, cbz/cbnz (innerhalb der Funktion harmlos)
SPRUNG = re.compile(r"^\s*([0-9a-f]+):\s+(?:[0-9a-f]{4}\s?){1,2}\s+(bl|blx|b(?:\.w|\.n)?|b[a-z]{2}(?:\.w|\.n)?|cbn?z)\s+"
                    r"(?:r\d+,\s*)?([0-9a-f]+)\s+<([^>]+)>")
FUNKTION = re.compile(r"^([0-9a-f]{8}) <([^>]+)>:$")


def objdump_finden(angabe):
    if angabe:
        return angabe
    p = shutil.which("arm-none-eabi-objdump")
    if p:
        return p
    basen = [os.path.expanduser("~/.arduino15"),
             os.path.join(os.environ.get("LOCALAPPDATA", ""), "Arduino15"),
             os.path.expanduser("~/Library/Arduino15")]
    for b in basen:
        treffer = sorted(glob.glob(os.path.join(b, "packages", "rp2040", "tools", "pqt-gcc", "*", "bin",
                                                "arm-none-eabi-objdump*")))
        if treffer:
            return treffer[-1]
    return None


def wurzeln_aus_map(map_datei):
    """Startadressen der .time_critical-Abschnitte aus Objekten des Sketches."""
    wurzeln = []
    zeilen = open(map_datei, encoding="utf-8", errors="replace").read().splitlines()
    for i, z in enumerate(zeilen):
        m = re.match(r"^ (\.time_critical\.\S+)\s*(?:(0x[0-9a-f]+)\s+(0x[0-9a-f]+)\s+(\S.*))?$", z)
        if not m:
            continue
        name, adr, groesse, obj = m.groups()
        if adr is None and i + 1 < len(zeilen):   # lange Namen: Adresse in der nächsten Zeile
            m2 = re.match(r"^\s+(0x[0-9a-f]+)\s+(0x[0-9a-f]+)\s+(\S.*)$", zeilen[i + 1])
            if not m2:
                continue
            adr, groesse, obj = m2.groups()
        if int(groesse, 16) == 0:
            continue
        pfad = obj.replace("\\", "/")
        if "/sketch/" in pfad:
            wurzeln.append((int(adr, 16), name[len(".time_critical."):]))
    return wurzeln


def main():
    ap = argparse.ArgumentParser(description="Interrupt-Routinen auf Aufrufe in den Flash prüfen")
    ap.add_argument("ordner", help="Build-Ordner (--build-path von arduino-cli)")
    ap.add_argument("--objdump", help="Pfad zu arm-none-eabi-objdump")
    a = ap.parse_args()

    elf = glob.glob(os.path.join(a.ordner, "*.elf"))
    mapd = glob.glob(os.path.join(a.ordner, "*.map"))
    if not elf or not mapd:
        print(f"FEHLER: keine .elf/.map-Datei in {a.ordner}")
        return 2
    od = objdump_finden(a.objdump)
    if not od:
        print("FEHLER: arm-none-eabi-objdump nicht gefunden (--objdump angeben)")
        return 2

    wurzeln = wurzeln_aus_map(mapd[0])
    if not wurzeln:
        print("FEHLER: keine .time_critical-Abschnitte des Sketches in der Map-Datei gefunden")
        return 2

    text = subprocess.run([od, "-d", elf[0]], capture_output=True, text=True, check=True).stdout

    # Funktionen im RAM mit ihren Sprüngen
    funktionen = {}      # Start -> (Name, [(Adresse, Befehl, Ziel, Zielname)])
    aktuell = None
    for z in text.splitlines():
        m = FUNKTION.match(z)
        if m:
            start = int(m.group(1), 16)
            aktuell = start if RAM_ANFANG <= start < RAM_ENDE else None
            if aktuell is not None:
                funktionen[aktuell] = (m.group(2), [])
            continue
        if aktuell is None:
            continue
        s = SPRUNG.match(z)
        if s:
            funktionen[aktuell][1].append((int(s.group(1), 16), s.group(2), int(s.group(3), 16), s.group(4)))

    starts = sorted(funktionen)

    def funktion_von(adr):
        lo, hi = 0, len(starts) - 1
        best = None
        while lo <= hi:
            mid = (lo + hi) // 2
            if starts[mid] <= adr:
                best = starts[mid]
                lo = mid + 1
            else:
                hi = mid - 1
        return best

    fehler = []
    besucht = set()
    offen = []
    for adr, name in wurzeln:
        f = funktion_von(adr)
        if f is None:
            print(f"FEHLER: Funktion zu {name} (0x{adr:08x}) nicht im Disassemblat")
            return 2
        offen.append((f, name))

    while offen:
        f, weg = offen.pop()
        if f in besucht:
            continue
        besucht.add(f)
        name, spruenge = funktionen[f]
        for adr, befehl, ziel, zielname in spruenge:
            if "veneer" in zielname or FLASH_ANFANG <= ziel < FLASH_ENDE:
                fehler.append(f"  {weg}: {name} @0x{adr:08x}: {befehl} -> {zielname} (Flash)")
            elif RAM_ANFANG <= ziel < RAM_ENDE:
                zf = funktion_von(ziel)
                if zf is not None and zf != f:
                    offen.append((zf, f"{weg} -> {funktionen[zf][0]}"))

    print(f"Interrupt-Routinen im RAM: {len(wurzeln)} Wurzeln, {len(besucht)} Funktionen geprüft")
    for _, name in wurzeln:
        print(f"  {name}")
    if fehler:
        print("FEHLER: Aufrufe in den Flash aus Interrupt-Code:")
        print("\n".join(fehler))
        return 1
    print("OK: kein Aufruf in den Flash")
    return 0


if __name__ == "__main__":
    sys.exit(main())
