#!/usr/bin/env python3
"""
build_companion.py - builds the companion (smartphone web app) from the press page of the firmware.

Takes the raw string literals from src/web/pages/press.h (page), style.h (style.css) and language.h (language.js) and
writes a static web app to companion/dist/ together with the files from companion/:
  index.html    press page with relative paths, router.js before the page script, bar (toolbar.html) after
                <main id="top">, manifest and icons, <body class="companion"> (range view)
  style.css, language.js, router.js, companion.css, manifest.webmanifest, icon.svg, icon-192.png, icon-512.png,
                example.wza (example batch, loaded as long as the device has never held a batch)
  sw.js         service worker with VERSION = checksum of all files (new cache on every change)
The CI publishes companion/dist/ via GitHub Pages (.github/workflows/companion.yml).

Call:  python tools/build_companion.py [target folder]
Local test:  python -m http.server -d companion/dist 8000  ->  http://localhost:8000/
(localhost counts as a secure context: service worker and installation work there too.)
"""
import hashlib
import re
import shutil
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
PAGES = ROOT / "src" / "web" / "pages"
SOURCE = ROOT / "companion"
COPY = ["router.js", "companion.css", "manifest.webmanifest", "icon.svg", "icon-192.png", "icon-512.png",
        "example.wza"]


def literal(file):
    """Content of the raw string literal R"X( ... )X" of a page."""
    text = (PAGES / file).read_text(encoding="utf-8")
    m = re.search(r'R"(\w+)\((.*)\)\1"', text, re.S)
    if not m:
        raise SystemExit(f"{file}: no raw string found")
    return m.group(2)


def replace(text, old, new):
    if text.count(old) != 1:
        raise SystemExit(f"press.h: expected exactly once: {old!r}")
    return text.replace(old, new)


def main():
    target = Path(sys.argv[1]) if len(sys.argv) > 1 else SOURCE / "dist"
    if target.exists():
        shutil.rmtree(target)
    target.mkdir(parents=True)

    page = literal("press.h")
    page = replace(page, "<title>OpenSmartPress – seating</title>", "<title>OpenSmartPress – companion</title>")
    page = replace(page, '<link rel="stylesheet" href="/style.css">',
                   '<link rel="stylesheet" href="style.css"><link rel="stylesheet" href="companion.css">\n'
                   '<link rel="manifest" href="manifest.webmanifest"><meta name="theme-color" content="#283A44">\n'
                   '<link rel="icon" href="icon.svg"><link rel="apple-touch-icon" href="icon-192.png">\n'
                   '<meta name="apple-mobile-web-app-capable" content="yes">')
    # language.js first: it moves browser settings of older versions, which router.js reads
    page = replace(page, '<script src="/language.js"></script>',
                   '<script src="language.js"></script><script src="router.js"></script>')
    bar = (SOURCE / "toolbar.html").read_text(encoding="utf-8")
    page = replace(page, '<main id="top">', '<main id="top">\n' + bar)
    page = replace(page, "</style></head><body>", '</style></head><body class="companion">')

    files = {
        "index.html": page.encode("utf-8"),
        "style.css": literal("style.h").encode("utf-8"),
        "language.js": literal("language.h").encode("utf-8"),
    }
    for name in COPY:
        files[name] = (SOURCE / name).read_bytes()
    checksum = hashlib.sha256()
    for name in sorted(files):
        checksum.update(name.encode() + b"\0" + files[name])
    version = checksum.hexdigest()[:12]
    sw = (SOURCE / "sw.js").read_text(encoding="utf-8")
    if sw.count("__VERSION__") != 1:
        raise SystemExit("sw.js: placeholder __VERSION__ is missing")
    files["sw.js"] = sw.replace("__VERSION__", version).encode("utf-8")

    for name, content in files.items():
        (target / name).write_bytes(content)
    print(f"Companion {version}: {len(files)} files, {sum(map(len, files.values())) // 1024} KB -> {target}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
