#!/usr/bin/env python3
"""
check_language.py - checks that every English text of the web UI has a German translation.

Reads the pages src/web/pages/device.h, press.h, wifi.h and setup.h as well as the bar (companion/toolbar.html) and
the texts tx("...") in companion/router.js of the companion and collects
  - static text (text nodes outside <script>/<style>/<pre>), title, placeholder and aria-label attributes,
  - the keys of all calls T("...") in the scripts and the texts in REASONS, STATUS, ERRORS and TIPS,
and compares them with the dictionary GERMAN in src/web/pages/language.h.
Firmware texts (TF) are only in FIRMWARE_GERMAN and are not checked.

Call:  python tools/check_language.py         (returns 1 if translations are missing)
       python tools/check_language.py --list  (print all needed keys)
"""
import json
import re
import sys
from html.parser import HTMLParser
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
PAGES = ROOT / "src" / "web" / "pages"
LETTER = re.compile(r"[A-Za-zÄÖÜäöüß]")
# The same in both languages (units, names, symbols): no dictionary entry needed
SAME = {"EcklC", "OpenSmartPress", "ADS1256", "HB808C", "Info", "Counts", "µV", "Pause", "Auto", "CSV", "JSON", "SPS",
        "Pos.", "mm", "g", "N", "kg", "lbs", "Status", "Name", "Min", "Max", "σ", "Language / Sprache", "DE", "EN",
        "Position", "Simulation", "R", "START", "WLAN", "OpenSmart", "Press", "System", "Firmware", "Phase", "Hotspot", "Wind",
        "m/s", "fps", "mm/s", "ms", "µm/N", "A+B {0} (n {1})", "▲ 5 mm", "▲ 1 mm", "▼ 1 mm", "▼ 5 mm"}
SMOOTHING = re.compile(r"^[\d.,]+ s$")                  # smoothing options, rewritten by the script


def norm(s):
    return re.sub(r"\s+", " ", s).strip()


def literal(file):
    """Content of the raw string literal R"X( ... )X" of a page."""
    text = file.read_text(encoding="utf-8")
    m = re.search(r'R"(\w+)\((.*)\)\1"', text, re.S)
    if not m:
        raise SystemExit(f"{file}: no raw string found")
    return m.group(2)


class Collector(HTMLParser):
    def __init__(self):
        super().__init__(convert_charrefs=True)
        self.texts, self.scripts, self.stack = [], [], []

    def handle_starttag(self, tag, attrs):
        if tag in ("script", "style", "pre", "title"):
            self.stack.append(tag)
        for name, value in attrs:
            if name in ("title", "placeholder", "aria-label") and value and LETTER.search(value):
                self.texts.append(norm(value))

    def handle_endtag(self, tag):
        if self.stack and self.stack[-1] == tag:
            self.stack.pop()

    def handle_data(self, data):
        if self.stack and self.stack[-1] == "script":
            self.scripts.append(data)
            return
        if self.stack and self.stack[-1] in ("style", "pre"):
            return
        t = norm(data)
        if t and LETTER.search(t):
            self.texts.append(t)


STRING = r'"((?:[^"\\]|\\.)*)"|\'((?:[^\'\\]|\\.)*)\''


def unescape(s):
    return re.sub(r"\\(.)", r"\1", s)


def js_strings(part):
    return [unescape(a or b) for a, b in re.findall(STRING, part)]


def keys_of_script(js):
    keys = [unescape(a or b) for a, b in re.findall(r"\bT\(\s*(?:" + STRING + r")", js)]
    for name in ("REASONS", "STATUS", "ERRORS"):
        m = re.search(r"const " + name + r"=\[(.*?)\];", js, re.S)
        if m:
            keys += js_strings(m.group(1))
    m = re.search(r"const TIPS=\{(.*?)\};", js, re.S)
    if m:
        keys += js_strings(m.group(1))
    keys += re.findall(r'\b(?:gr|dt)\("([^"]+)"\)', js)
    return [k for k in keys if LETTER.search(k)]


def dictionary():
    text = (PAGES / "language.h").read_text(encoding="utf-8")
    m = re.search(r"/\*GERMAN\*/(.*?)/\*END\*/", text, re.S)
    if not m:
        raise SystemExit("language.h: marks /*GERMAN*/ ... /*END*/ are missing")
    pairs = json.loads(m.group(1), object_pairs_hook=list)
    double = [k for i, (k, _) in enumerate(pairs) if any(k == q for q, _ in pairs[:i])]
    return dict(pairs), double


def main():
    needed = {}
    for file in ("device.h", "press.h", "wifi.h", "setup.h"):
        c = Collector()
        c.feed(literal(PAGES / file))
        for t in c.texts + keys_of_script("\n".join(c.scripts)):
            needed.setdefault(t, file)
    # Companion: bar (static HTML) and texts of the router
    c = Collector()
    c.feed((ROOT / "companion" / "toolbar.html").read_text(encoding="utf-8"))
    for t in c.texts:
        needed.setdefault(t, "companion/toolbar.html")
    router = (ROOT / "companion" / "router.js").read_text(encoding="utf-8")
    for a, b in re.findall(r"\btx\(\s*(?:" + STRING + r")", router):
        if LETTER.search(a or b):
            needed.setdefault(unescape(a or b), "companion/router.js")
    if "--list" in sys.argv:
        for k, d in needed.items():
            print(f"{d}\t{k}")
        return 0
    german, double = dictionary()
    missing = [(d, k) for k, d in needed.items() if k not in german and k not in SAME and not SMOOTHING.match(k)]
    empty = [k for k, v in german.items() if not v.strip()]
    for d, k in missing:
        print(f"MISSING ({d}): {k}")
    for k in empty:
        print(f"EMPTY: {k}")
    for k in double:
        print(f"TWICE: {k}")
    print(f"{len(needed)} texts, {len(german)} translations, {len(missing)} missing")
    return 1 if missing or empty or double else 0


if __name__ == "__main__":
    sys.exit(main())
