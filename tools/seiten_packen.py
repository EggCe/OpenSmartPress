#!/usr/bin/env python3
"""
seiten_packen.py - gzip-Fassungen der Webseiten erzeugen bzw. prüfen

Die Seiten werden in src/web/seiten/*.h als C++-Rohstring gepflegt (dort ändern; tools/sprache_pruefen.py liest
sie). Die Firmware liefert aber die gzip-Fassung aus src/web/seiten/gz/*.h aus (ca. ein Viertel der Größe, kürzere
Übertragung über WLAN). Nach jeder Änderung an einer Seite:

    python tools/seiten_packen.py            # gz/*.h neu schreiben
    python tools/seiten_packen.py --pruefen  # nur prüfen, ob gz/*.h zur Quelle passt (CI)

Geprüft wird durch Entpacken und Vergleichen mit der Quelle, nicht durch erneutes Packen: so stören
unterschiedliche zlib-Fassungen (PC/CI) nicht.
"""
import argparse
import gzip
import os
import re
import sys

WURZEL = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SEITEN = os.path.join(WURZEL, "src", "web", "seiten")
ZIEL = os.path.join(SEITEN, "gz")
QUELLEN = ["webui.h", "presse.h", "webstil.h", "sprache.h", "wlan_seite.h", "einrichtung.h"]

ROHSTRING = re.compile(r'static const char (\w+)\[\] = R"(\w+)\((.*?)\)\2"\s*;', re.S)
BYTES = re.compile(r"0x([0-9a-f]{2})")


def quelle_lesen(datei):
    """(Name, Inhalt als Bytes) des einzigen Rohstrings einer Seite; Zeilenenden wie im Compiler (LF)."""
    text = open(os.path.join(SEITEN, datei), encoding="utf-8").read().replace("\r\n", "\n")
    treffer = ROHSTRING.findall(text)
    if len(treffer) != 1:
        raise SystemExit(f"FEHLER: {datei}: genau ein 'static const char NAME[] = R\"X(...)X\";' erwartet")
    name, _, inhalt = treffer[0]
    return name, inhalt.encode("utf-8")


def zieldatei(datei):
    return os.path.join(ZIEL, datei[:-2] + "_gz.h")


def schreiben(datei, name, daten):
    gz = gzip.compress(daten, compresslevel=9, mtime=0)
    zeilen = [
        f"// Automatisch erzeugt von tools/seiten_packen.py aus src/web/seiten/{datei} - NICHT von Hand ändern.",
        f"// {len(daten)} Byte -> {len(gz)} Byte gzip",
        "#pragma once",
        "#include <stddef.h>",
        "#include <stdint.h>",
        "",
        f"static const uint8_t {name}_GZ[] = {{",
    ]
    for i in range(0, len(gz), 20):
        zeilen.append("  " + ",".join(f"0x{b:02x}" for b in gz[i:i + 20]) + ",")
    zeilen += ["};", f"static constexpr size_t {name}_GZ_LAENGE = sizeof({name}_GZ);", ""]
    with open(zieldatei(datei), "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(zeilen))
    return len(gz)


def pruefen(datei, name, daten):
    pfad = zieldatei(datei)
    if not os.path.exists(pfad):
        return f"{os.path.relpath(pfad, WURZEL)} fehlt"
    text = open(pfad, encoding="utf-8").read()
    m = re.search(r"static const uint8_t (\w+)_GZ\[\] = \{(.*?)\};", text, re.S)
    if not m or m.group(1) != name:
        return f"{os.path.relpath(pfad, WURZEL)}: Feld {name}_GZ nicht gefunden"
    try:
        entpackt = gzip.decompress(bytes(int(h, 16) for h in BYTES.findall(m.group(2))))
    except OSError as e:
        return f"{os.path.relpath(pfad, WURZEL)}: kein gültiges gzip ({e})"
    if entpackt != daten:
        return f"{os.path.relpath(pfad, WURZEL)} passt nicht zu src/web/seiten/{datei}"
    return None


def main():
    ap = argparse.ArgumentParser(description="gzip-Fassungen der Webseiten erzeugen bzw. prüfen")
    ap.add_argument("--pruefen", action="store_true", help="nur prüfen (Rückgabewert 1 bei Abweichung)")
    a = ap.parse_args()

    fehler = []
    for datei in QUELLEN:
        name, daten = quelle_lesen(datei)
        if a.pruefen:
            f = pruefen(datei, name, daten)
            if f:
                fehler.append(f)
        else:
            os.makedirs(ZIEL, exist_ok=True)
            n = schreiben(datei, name, daten)
            print(f"{datei:14s} {len(daten):7d} -> {n:6d} Byte")
    if fehler:
        print("FEHLER: gzip-Fassungen veraltet - 'python tools/seiten_packen.py' ausführen:")
        print("\n".join("  " + f for f in fehler))
        return 1
    if a.pruefen:
        print(f"OK: {len(QUELLEN)} gzip-Fassungen passen zur Quelle")
    return 0


if __name__ == "__main__":
    sys.exit(main())
