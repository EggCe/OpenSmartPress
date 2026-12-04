#!/usr/bin/env python3
"""Prüft die Werkzeugliste der MCP-Schnittstelle (WERKZEUGE in src/web/mcp_web.cpp).

Die Liste steht als C++-Rohstring R"J(...)J" in der Firmware und geht bei tools/list unverändert an den Agenten.
Geprüft wird: gültiges JSON, jedes Werkzeug hat name, description und inputSchema (type object), und die Namen
stimmen mit WERKZEUG_LISTE (Zuordnung Name -> Funktion) überein.

Aufruf aus dem Sketch-Verzeichnis: python tools/mcp_pruefen.py   (läuft auch in .github/workflows/firmware.yml)
"""
import json
import pathlib
import re
import sys

QUELLE = pathlib.Path(__file__).resolve().parent.parent / "src" / "web" / "mcp_web.cpp"


def main() -> int:
    text = QUELLE.read_text(encoding="utf-8")
    roh = re.search(r'WERKZEUGE\[\] = R"J\((.*?)\)J"', text, re.S)
    if not roh:
        print("FEHLER: WERKZEUGE nicht gefunden")
        return 1
    try:
        liste = json.loads(roh.group(1))
    except json.JSONDecodeError as e:
        print(f"FEHLER: WERKZEUGE ist kein gültiges JSON: {e}")
        return 1
    fehler = 0
    namen = []
    for w in liste.get("tools", []):
        name = w.get("name", "?")
        namen.append(name)
        schema = w.get("inputSchema", {})
        if not w.get("description") or schema.get("type") != "object":
            print(f"FEHLER: Werkzeug {name}: description oder inputSchema (type object) fehlt")
            fehler += 1
    zuordnung = re.search(r"WERKZEUG_LISTE\[\] = \{(.*?)\};", text, re.S)
    belegt = re.findall(r'\{"([a-z_]+)",', zuordnung.group(1)) if zuordnung else []
    if sorted(belegt) != sorted(namen):
        print(f"FEHLER: tools/list {sorted(namen)} passt nicht zu WERKZEUG_LISTE {sorted(belegt)}")
        fehler += 1
    if not namen:
        print("FEHLER: keine Werkzeuge")
        fehler += 1
    print(f"{len(namen)} MCP-Werkzeuge, {fehler} Fehler")
    return 1 if fehler else 0


if __name__ == "__main__":
    sys.exit(main())
