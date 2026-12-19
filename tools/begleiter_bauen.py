#!/usr/bin/env python3
"""
begleiter_bauen.py - baut den Begleiter (Smartphone-Web-App) aus der Pressseite der Firmware.

Nimmt die Raw-String-Literale aus src/web/seiten/presse.h (Seite), webstil.h (stil.css) und sprache.h
(sprache.js) und schreibt mit den Dateien aus begleiter/ eine statische Web-App nach begleiter/dist/:
  index.html    Pressseite mit relativen Pfaden, weiche.js vor allen anderen Skripten, Leiste (leiste.html)
                hinter <main id="oben">, Manifest und Symbole, <body class="begleiter"> (Ansicht Schießstand)
  stil.css, sprache.js, weiche.js, begleiter.css, manifest.webmanifest, icon.svg, icon-192.png, icon-512.png,
                beispiel.wza (Beispiel-Los, wird geladen, solange auf dem Gerät noch nie ein Los lag)
  sw.js         Service Worker mit VERSION = Prüfsumme aller Dateien (neuer Cache bei jeder Änderung)
Die CI veröffentlicht begleiter/dist/ über GitHub Pages (.github/workflows/begleiter.yml).

Aufruf:  python tools/begleiter_bauen.py [Zielordner]
Lokal testen:  python -m http.server -d begleiter/dist 8000  ->  http://localhost:8000/
(localhost gilt als sicherer Kontext: Service Worker und Installation funktionieren dort auch.)
"""
import hashlib
import re
import shutil
import sys
from pathlib import Path

WURZEL = Path(__file__).resolve().parent.parent
SEITEN = WURZEL / "src" / "web" / "seiten"
QUELLE = WURZEL / "begleiter"
KOPIEREN = ["weiche.js", "begleiter.css", "manifest.webmanifest", "icon.svg", "icon-192.png", "icon-512.png",
            "beispiel.wza"]


def literal(datei):
    """Inhalt des Raw-String-Literals R"X( ... )X" einer Seite."""
    text = (SEITEN / datei).read_text(encoding="utf-8")
    m = re.search(r'R"(\w+)\((.*)\)\1"', text, re.S)
    if not m:
        raise SystemExit(f"{datei}: kein Raw-String gefunden")
    return m.group(2)


def ersetzen(text, alt, neu):
    if text.count(alt) != 1:
        raise SystemExit(f"presse.h: Stelle nicht genau einmal gefunden: {alt!r}")
    return text.replace(alt, neu)


def main():
    ziel = Path(sys.argv[1]) if len(sys.argv) > 1 else QUELLE / "dist"
    if ziel.exists():
        shutil.rmtree(ziel)
    ziel.mkdir(parents=True)

    seite = literal("presse.h")
    seite = ersetzen(seite, "<title>OpenSmartPress – Setzen</title>", "<title>OpenSmartPress – Begleiter</title>")
    seite = ersetzen(seite, '<link rel="stylesheet" href="/stil.css">',
                     '<link rel="stylesheet" href="stil.css"><link rel="stylesheet" href="begleiter.css">\n'
                     '<link rel="manifest" href="manifest.webmanifest"><meta name="theme-color" content="#283A44">\n'
                     '<link rel="icon" href="icon.svg"><link rel="apple-touch-icon" href="icon-192.png">\n'
                     '<meta name="apple-mobile-web-app-capable" content="yes">')
    seite = ersetzen(seite, '<script src="/sprache.js"></script>',
                     '<script src="weiche.js"></script><script src="sprache.js"></script>')
    leiste = (QUELLE / "leiste.html").read_text(encoding="utf-8")
    seite = ersetzen(seite, '<main id="oben">', '<main id="oben">\n' + leiste)
    seite = ersetzen(seite, "</style></head><body>", '</style></head><body class="begleiter">')

    dateien = {
        "index.html": seite.encode("utf-8"),
        "stil.css": literal("webstil.h").encode("utf-8"),
        "sprache.js": literal("sprache.h").encode("utf-8"),
    }
    for name in KOPIEREN:
        dateien[name] = (QUELLE / name).read_bytes()
    pruef = hashlib.sha256()
    for name in sorted(dateien):
        pruef.update(name.encode() + b"\0" + dateien[name])
    version = pruef.hexdigest()[:12]
    sw = (QUELLE / "sw.js").read_text(encoding="utf-8")
    if sw.count("__VERSION__") != 1:
        raise SystemExit("sw.js: Platzhalter __VERSION__ fehlt")
    dateien["sw.js"] = sw.replace("__VERSION__", version).encode("utf-8")

    for name, inhalt in dateien.items():
        (ziel / name).write_bytes(inhalt)
    print(f"Begleiter {version}: {len(dateien)} Dateien, {sum(map(len, dateien.values())) // 1024} KB -> {ziel}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
