"""Erzeugt das KiCad-Projekt pcb/steuerplatine/ aus entwurf.py.

Aufruf mit dem Python von KiCad (enthält pcbnew):
    "C:/Program Files/KiCad/10.0/bin/python.exe" pcb/werkzeug/platine_erzeugen.py [--nur-schaltplan | --nur-felder]

--nur-felder: Schaltplan neu, in der vorhandenen Platine nur Werte und LCSC-Nummern abgleichen (Leiterbahnen bleiben).

Schaltplan: Symbole mit Netz-Labels an jedem Pin (keine Drähte), nach Blöcken gruppiert.
Platine: Footprints platziert, Netze zugewiesen, GND-Flächen auf beiden Lagen. Leiterbahnen werden nicht
erzeugt — Platinen-Änderungen in KiCad nach dem ersten Lauf nicht überschreiben (Skript erzeugt neu)!
"""
import json
import math
import os
import sys
import uuid

HIER = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HIER)
from sexpr import Sym, kind, kinder, lesen, schreiben  # noqa: E402
import entwurf  # noqa: E402

KICAD = os.environ.get('KICAD_DIR', 'C:/Program Files/KiCad/10.0')
SYMLIB = KICAD + '/share/kicad/symbols/'
FPLIB = KICAD + '/share/kicad/footprints/'
PROJ = 'steuerplatine'
ZIEL = os.path.normpath(os.path.join(HIER, '..', PROJ))
EIGENE_LIB = 'Waegezelle'

# Feste UUIDs aus dem Namen, damit wiederholte Läufe stabile Dateien ergeben
NS = uuid.UUID('6f1c1d3e-6a54-4f53-9a8e-2b6f5f0a7e11')


def uid(*teile):
    return str(uuid.uuid5(NS, '/'.join(str(t) for t in teile)))


S = Sym


def fx(groesse=1.27, verstecken=False, justify=None):
    e = [S('effects'), [S('font'), [S('size'), groesse, groesse]]]
    if justify:
        e.append([S('justify')] + [S(j) for j in justify.split()])
    if verstecken:
        e.append([S('hide'), S('yes')])
    return e


# ------------------------------------------------------------------ eigene Symbole
def ads1256_symbol():
    links = ['AVDD', 'AGND', 'VREFN', 'VREFP', 'AINCOM', 'AIN0', 'AIN1', 'AIN2', 'AIN3', 'AIN4', 'AIN5', 'AIN6',
             'AIN7', 'SYNC/~{PDWN}']
    rechts = ['~{RESET}', 'DVDD', 'DGND', 'XTAL2', 'XTAL1/CLKIN', '~{CS}', '~{DRDY}', 'DOUT', 'DIN', 'SCLK',
              'D0/CLKOUT', 'D1', 'D2', 'D3']
    typ = {'AVDD': 'power_in', 'AGND': 'power_in', 'DVDD': 'power_in', 'DGND': 'power_in', 'DOUT': 'tri_state',
           '~{DRDY}': 'output', 'D0/CLKOUT': 'bidirectional', 'D1': 'bidirectional', 'D2': 'bidirectional',
           'D3': 'bidirectional', 'XTAL2': 'passive', 'XTAL1/CLKIN': 'passive', 'VREFN': 'input', 'VREFP': 'input'}
    pins = []
    for i, n in enumerate(links):
        pins.append((str(i + 1), n, -17.78, 16.51 - i * 2.54, 0))
    for i, n in enumerate(rechts):
        pins.append((str(i + 15), n, 17.78, -16.51 + i * 2.54, 180))
    pin_e = []
    for nr, name, x, y, w in pins:
        pin_e.append([S('pin'), S(typ.get(name, 'input')), S('line'), [S('at'), x, y, w], [S('length'), 5.08],
                      [S('name'), name, fx()], [S('number'), nr, fx()]])
    name = 'ADS1256'
    return [S('symbol'), name, [S('pin_names'), [S('offset'), 1.016]], [S('exclude_from_sim'), S('no')],
            [S('in_bom'), S('yes')], [S('on_board'), S('yes')],
            [S('property'), 'Reference', 'U', [S('at'), 0, 20.32, 0], fx()],
            [S('property'), 'Value', name, [S('at'), 0, -20.32, 0], fx()],
            [S('property'), 'Footprint', 'Package_SO:SSOP-28_5.3x10.2mm_P0.65mm', [S('at'), 0, 0, 0], fx(verstecken=True)],
            [S('property'), 'Datasheet', 'https://www.ti.com/lit/ds/symlink/ads1256.pdf', [S('at'), 0, 0, 0],
             fx(verstecken=True)],
            [S('property'), 'Description', '24-Bit-ADC, 8 Kanäle, 30 kSPS, PGA 1-64, SPI', [S('at'), 0, 0, 0],
             fx(verstecken=True)],
            [S('symbol'), name + '_0_1',
             [S('rectangle'), [S('start'), -12.7, 19.05], [S('end'), 12.7, -19.05],
              [S('stroke'), [S('width'), 0.254], [S('type'), S('default')]], [S('fill'), [S('type'), S('background')]]]],
            [S('symbol'), name + '_1_1'] + pin_e]


EIGENE = {'ADS1256': ads1256_symbol()}


# ------------------------------------------------------------------ eigene Footprints
def kf301_footprint(n):
    """Feste Schraubklemme KF301-5.0 (Cixi Kefa) mit n Polen: Raster 5,0 mm, Körper 5n x 7,6 mm, Bohrung laut
    Datenblatt 1,2 mm (hier 1,3 mm wie Phoenix MKDS). Drahteinführung auf +y, Pinreihe 4,0 mm dahinter
    (entwurf.KF301_STIFT). Courtyard seitlich 0,05 mm innerhalb der Blockkante, damit aneinandergesteckte Blöcke
    (J21–J23, J31/J32) keinen Überlapp melden."""
    name = f'KF301-5.0_1x{n:02d}_P5.00mm'
    st = entwurf.KF301_STIFT
    x0, x1 = -2.5, 5.0 * (n - 1) + 2.5
    y0, y1 = -(7.6 - st), st  # Rückseite, Einführung
    z = []

    def rect(a, b, c, d, lage, breite):
        z.append(f'\t(fp_rect (start {a:g} {b:g}) (end {c:g} {d:g}) (stroke (width {breite:g}) (type solid)) '
                 f'(fill no) (layer "{lage}"))')

    def text(art, wert, y, lage, versteckt=False):
        z.append(f'\t(property "{art}" "{wert}" (at {(x0 + x1) / 2:g} {y:g} 0) (layer "{lage}")'
                 + (' (hide yes)' if versteckt else '') + ' (effects (font (size 1 1) (thickness 0.15))))')

    z += [f'(footprint "{name}"', '\t(version 20260206)', '\t(generator "platine_erzeugen")', '\t(layer "F.Cu")',
          f'\t(descr "Schraubklemme Cixi Kefa KF301-5.0-{n}P, fest, {n} Pole, Raster 5,0 mm, Koerper {5 * n:g} x 7,6 mm, '
          'aneinandersteckbar, LCSC C474881 (2P) / C474882 (3P)")',
          '\t(tags "Schraubklemme KF301 5.0mm THT")']
    text('Reference', 'REF**', y0 - 1.2, 'F.SilkS', versteckt=True)
    text('Value', name, y1 + 1.2, 'F.Fab')
    z.append('\t(attr through_hole)')
    rect(x0, y0, x1, y1, 'F.Fab', 0.1)
    rect(x0, y0 - 0.12, x1, y1 + 0.12, 'F.SilkS', 0.12)
    z.append(f'\t(fp_line (start {x0 + 0.5:g} {y1 - 1.2:g}) (end {x1 - 0.5:g} {y1 - 1.2:g}) '
             '(stroke (width 0.12) (type solid)) (layer "F.SilkS"))')
    rect(x0 + 0.05, y0 - 0.25, x1 - 0.05, y1 + 0.25, 'F.CrtYd', 0.05)
    for i in range(n):
        form = 'rect' if i == 0 else 'circle'
        z.append(f'\t(pad "{i + 1}" thru_hole {form} (at {5.0 * i:g} 0) (size 2.4 2.4) (drill 1.3) '
                 '(layers "*.Cu" "*.Mask") (remove_unused_layers no))')
    z.append(f'\t(model "${{KICAD10_3DMODEL_DIR}}/TerminalBlock_Phoenix.3dshapes/'
             f'TerminalBlock_Phoenix_MKDS-1,5-{n}_1x{n:02d}_P5.00mm_Horizontal.step"')
    z.append('\t\t(offset (xyz 0 0 0)) (scale (xyz 1 1 1)) (rotate (xyz 0 0 0)))')
    z.append(')')
    return name, '\n'.join(z) + '\n'


def footprints_schreiben():
    """Eigene Footprints nach steuerplatine/Waegezelle.pretty + fp-lib-table."""
    ordner = os.path.join(ZIEL, EIGENE_LIB + '.pretty')
    os.makedirs(ordner, exist_ok=True)
    for n in (2, 3):
        name, text = kf301_footprint(n)
        with open(os.path.join(ordner, name + '.kicad_mod'), 'w', encoding='utf-8', newline='\n') as f:
            f.write(text)
    with open(os.path.join(ZIEL, 'fp-lib-table'), 'w', encoding='utf-8', newline='\n') as f:
        f.write('(fp_lib_table\n\t(version 7)\n\t(lib (name "%s")(type "KiCad")(uri "${KIPRJMOD}/%s.pretty")'
                '(options "")(descr "Eigene Footprints Steuerplatine"))\n)\n' % (EIGENE_LIB, EIGENE_LIB))


def fp_laden(fpid):
    import pcbnew
    lib, name = fpid.split(':')
    pfad = os.path.join(ZIEL, lib + '.pretty') if lib == EIGENE_LIB else FPLIB + lib + '.pretty'
    return pcbnew.FootprintLoad(pfad, name)

# ------------------------------------------------------------------ Bibliothekssymbole laden
_libs = {}


def _lib(name):
    if name not in _libs:
        with open(SYMLIB + name + '.kicad_sym', encoding='utf-8') as f:
            _libs[name] = lesen(f.read())
    return _libs[name]


def _finde(lib, name):
    for s in kinder(_lib(lib), 'symbol'):
        if s[1] == name:
            return s
    raise KeyError(f'{lib}:{name} nicht gefunden')


def lib_symbol(lib_id):
    """Symbol für lib_symbols im Schaltplan: 'extends' aufgelöst, Name mit Bibliotheks-Präfix."""
    lib, name = lib_id.split(':')
    if lib == EIGENE_LIB:
        s = [x for x in EIGENE[name]]
    else:
        s = _finde(lib, name)
        ext = kind(s, 'extends')
        if ext:
            basis = lib_symbol(f'{lib}:{ext[1]}')
            alt = basis[1].split(':')[1]
            props = {k[1]: k for k in kinder(s, 'property')}
            neu = [S('symbol'), name]
            for k in basis[2:]:
                if isinstance(k, list) and k and k[0] == 'property' and k[1] in props:
                    neu.append(props.pop(k[1]))
                elif isinstance(k, list) and k and k[0] == 'symbol':
                    neu.append([S('symbol'), name + k[1][len(alt):]] + k[2:])
                else:
                    neu.append(k)
            neu.extend(props.values())
            s = neu
    s = list(s)
    s[1] = f'{lib}:{name}'
    return s


def pins_von(sym):
    """[(nummer, name, typ, x, y, winkel)] aus einem aufgelösten Symbol (nur Einheit 1 / gemeinsame)."""
    aus = []
    for u in kinder(sym, 'symbol'):
        for p in kinder(u, 'pin'):
            at = kind(p, 'at')
            aus.append((kind(p, 'number')[1], kind(p, 'name')[1], str(p[1]), float(at[1]), float(at[2]),
                        float(at[3]) if len(at) > 3 else 0.0))
    return aus


def bbox_von(sym):
    xs, ys = [], []
    for u in kinder(sym, 'symbol'):
        for e in u:
            if not isinstance(e, list):
                continue
            if e[0] == 'pin':
                at = kind(e, 'at')
                xs.append(float(at[1]))
                ys.append(float(at[2]))
            elif e[0] == 'rectangle':
                for k in ('start', 'end'):
                    xs.append(float(kind(e, k)[1]))
                    ys.append(float(kind(e, k)[2]))
            elif e[0] == 'polyline':
                for xy in kinder(kind(e, 'pts'), 'xy'):
                    xs.append(float(xy[1]))
                    ys.append(float(xy[2]))
    if not xs:
        return -2.54, -2.54, 2.54, 2.54
    return min(xs), min(ys), max(xs), max(ys)


# ------------------------------------------------------------------ Schaltplan
RASTER = 2.54


def raster(v):
    return round(v / RASTER) * RASTER


def label_laenge(t):
    return 1.0 * len(t) + 2.5


def schaltplan():
    root = uid('root')
    teile = entwurf.TEILE
    flags = [dict(ref=f'#FLG0{i + 1}', sym='power:PWR_FLAG', wert='PWR_FLAG', fp='', pins={1: n}, block='Flags',
                  lcsc='') for i, n in enumerate(entwurf.PWR_FLAGS)]
    alle = teile + flags
    syms = {}
    for t in alle:
        if t['sym'] not in syms:
            syms[t['sym']] = lib_symbol(t['sym'])

    # Blöcke im Blatt (A2: 594 x 420 mm)
    bloecke = {
        'Versorgung': (20, 30, 300), 'Analog': (330, 30, 250), 'Pico': (20, 230, 170), 'Motor': (200, 230, 180),
        'Taster': (390, 230, 110), 'Mechanik': (510, 230, 70), 'Flags': (510, 300, 70),
        'Status': (20, 340, 300),
    }
    plaetze = {}
    for bname, (bx, by, bw) in bloecke.items():
        x, y, zeilenh = bx, by + 10, 0
        for t in [t for t in alle if t['block'] == bname]:
            sym = syms[t['sym']]
            x0, y0, x1, y1 = bbox_von(sym)
            netz = {str(k): v for k, v in t['pins'].items()}
            links = rechts = oben = unten = 0
            for nr, _, _, px, py, w in pins_von(sym):
                ln = label_laenge(netz.get(nr, ''))
                if w == 0:
                    links = max(links, ln)
                elif w == 180:
                    rechts = max(rechts, ln)
                elif w == 90:
                    unten = max(unten, ln)
                else:
                    oben = max(oben, ln)
            breite = (x1 - x0) + links + rechts + 8
            hoehe = (y1 - y0) + oben + unten + 8
            if x + breite > bx + bw and x > bx:
                x, y, zeilenh = bx, y + zeilenh, 0
            # Symbol-Ursprung: links + Abstand - x0 ; oben: Symbol-y nach oben -> Blatt-y nach unten
            ox = raster(x + links + 4 - x0)
            oy = raster(y + oben + 4 + y1)
            plaetze[t['ref']] = (ox, oy)
            x += breite
            zeilenh = max(zeilenh, hoehe)

    teile_e = []
    labels = []
    ncs = []
    for t in alle:
        sym = syms[t['sym']]
        ox, oy = plaetze[t['ref']]
        props = {k[1]: k for k in kinder(sym, 'property')}

        def prop(name, wert, verstecken=None):
            p = props.get(name)
            at = [S('at'), ox, oy, 0]
            eff = fx(verstecken=bool(verstecken))
            if p is not None:
                pa = kind(p, 'at')
                at = [S('at'), round(ox + float(pa[1]), 3), round(oy - float(pa[2]), 3), float(pa[3]) if len(pa) > 3 else 0]
                pe = kind(p, 'effects')
                versteckt = any(isinstance(k, list) and k[0] == 'hide' for k in pe) if pe else False
                eff = fx(verstecken=versteckt if verstecken is None else verstecken,
                         justify=' '.join(str(j) for j in kind(pe, 'justify')[1:]) if pe and kind(pe, 'justify') else None)
            return [S('property'), name, wert, at, eff]

        ist_flag = t['ref'].startswith('#')
        auf_platine = t.get('auf_platine', True) and not ist_flag
        e = [S('symbol'), [S('lib_id'), t['sym']], [S('at'), ox, oy, 0], [S('unit'), 1],
             [S('exclude_from_sim'), S('no')],
             [S('in_bom'), S('yes' if auf_platine and not t['ref'].startswith(('H', 'TP', 'FID')) else 'no')],
             [S('on_board'), S('yes' if auf_platine else 'no')], [S('dnp'), S('no')], [S('uuid'), uid('sym', t['ref'])],
             prop('Reference', t['ref'], verstecken=ist_flag), prop('Value', t['wert']),
             prop('Footprint', t['fp'], verstecken=True), prop('Datasheet', props['Datasheet'][2] if 'Datasheet' in props else '', verstecken=True),
             prop('Description', props['Description'][2] if 'Description' in props else '', verstecken=True)]
        if not ist_flag:
            e.append(prop('LCSC', t.get('lcsc', ''), verstecken=True))
        nummern = sorted({p[0] for p in pins_von(sym)}, key=lambda n: int(n) if n.isdigit() else 999)
        for nr in nummern:
            e.append([S('pin'), nr, [S('uuid'), uid('pin', t['ref'], nr)]])
        e.append([S('instances'), [S('project'), PROJ, [S('path'), '/' + root, [S('reference'), t['ref']], [S('unit'), 1]]]])
        teile_e.append(e)

        netz = {str(k): v for k, v in t['pins'].items()}
        gesehen = set()
        for nr, name, typ, px, py, w in pins_von(sym):
            x, y = round(ox + px, 3), round(oy - py, 3)
            if (nr, x, y) in gesehen:
                continue
            gesehen.add((nr, x, y))
            n = netz.get(nr)
            if n:
                aussen = {0: 180, 180: 0, 90: 270, 270: 90}[int(w) % 360]
                just = 'left bottom' if aussen in (0, 90) else 'right bottom'
                labels.append([S('global_label'), n, [S('shape'), S('passive')], [S('at'), x, y, aussen],
                               [S('fields_autoplaced'), S('yes')], fx(justify=just.split()[0]),
                               [S('uuid'), uid('lbl', t['ref'], nr, x, y)],
                               [S('property'), 'Intersheetrefs', '${INTERSHEET_REFS}', [S('at'), x, y, 0],
                                fx(verstecken=True)]])
            elif typ != 'no_connect' and not ist_flag:
                ncs.append([S('no_connect'), [S('at'), x, y], [S('uuid'), uid('nc', t['ref'], nr, x, y)]])

    texte = []
    for bname, (bx, by, bw) in bloecke.items():
        if bname in ('Flags',):
            continue
        texte.append([S('text'), bname, [S('exclude_from_sim'), S('no')], [S('at'), bx, by, 0],
                      fx(groesse=3, justify='left bottom'), [S('uuid'), uid('txt', bname)]])
    hinweis = ('Steuerplatine Waegezelle: 24 V -> LMR16006 (6,5 V) -> LT3042 (5,00 V analog) / AMS1117 (5 V digital). '
               'Netze ueber Labels verbunden. Erzeugt von pcb/werkzeug/platine_erzeugen.py aus entwurf.py.')
    texte.append([S('text'), hinweis, [S('exclude_from_sim'), S('no')], [S('at'), 20, 15, 0],
                  fx(groesse=2, justify='left bottom'), [S('uuid'), uid('txt', 'hinweis')]])

    sch = [S('kicad_sch'), [S('version'), 20250114], [S('generator'), 'eeschema'], [S('generator_version'), '9.0'],
           [S('uuid'), root], [S('paper'), 'A2'],
           [S('title_block'), [S('title'), 'Steuerplatine Waegezelle'], [S('rev'), '1.1'],
            [S('company'), 'OpenSmartPress'], [S('comment'), 1, 'Pico W / Pico 2 W, ADS1256, LT3042, 24 V']],
           [S('lib_symbols')] + list(syms.values())] + texte + labels + ncs + teile_e + [
        [S('sheet_instances'), [S('path'), '/', [S('page'), '1']]], [S('embedded_fonts'), S('no')]]
    with open(os.path.join(ZIEL, PROJ + '.kicad_sch'), 'w', encoding='utf-8', newline='\n') as f:
        f.write(schreiben(sch) + '\n')

    # eigene Symbolbibliothek + Tabellen
    lib = [S('kicad_symbol_lib'), [S('version'), 20251024], [S('generator'), 'platine_erzeugen'],
           [S('generator_version'), '10.0']] + [v for v in EIGENE.values()]
    with open(os.path.join(ZIEL, EIGENE_LIB + '.kicad_sym'), 'w', encoding='utf-8', newline='\n') as f:
        f.write(schreiben(lib) + '\n')
    with open(os.path.join(ZIEL, 'sym-lib-table'), 'w', encoding='utf-8', newline='\n') as f:
        f.write('(sym_lib_table\n\t(version 7)\n\t(lib (name "%s")(type "KiCad")(uri "${KIPRJMOD}/%s.kicad_sym")'
                '(options "")(descr "Eigene Symbole Steuerplatine"))\n)\n' % (EIGENE_LIB, EIGENE_LIB))
    return root


# ------------------------------------------------------------------ Projektdatei
def projekt():
    pfad = os.path.join(ZIEL, PROJ + '.kicad_pro')
    klassen = [dict(name='Default', clearance=0.2, track_width=0.25, via_diameter=0.6, via_drill=0.3,
                    microvia_diameter=0.3, microvia_drill=0.1, diff_pair_gap=0.25, diff_pair_width=0.2,
                    diff_pair_via_gap=0.25, wire_width=6, bus_width=12, line_style=0, pcb_color='rgba(0, 0, 0, 0.000)',
                    schematic_color='rgba(0, 0, 0, 0.000)', priority=2147483647)]
    muster = []
    for i, (name, k) in enumerate(entwurf.NETZKLASSEN.items()):
        klassen.append(dict(name=name, clearance=k['abstand'], track_width=k['breite'], via_diameter=0.8,
                            via_drill=0.4, microvia_diameter=0.3, microvia_drill=0.1, diff_pair_gap=0.25,
                            diff_pair_width=0.2, diff_pair_via_gap=0.25, wire_width=6, bus_width=12, line_style=0,
                            pcb_color='rgba(0, 0, 0, 0.000)', schematic_color='rgba(0, 0, 0, 0.000)', priority=i))
        muster += [dict(netclass=name, pattern=n) for n in k['netze']]
    pro = {
        'board': {'design_settings': {
            'defaults': {'board_outline_line_width': 0.1, 'copper_line_width': 0.2, 'silk_line_width': 0.12,
                         'silk_text_size_h': 0.8, 'silk_text_size_v': 0.8, 'silk_text_thickness': 0.12},
            'rules': {'min_clearance': 0.15, 'min_track_width': 0.127, 'min_via_diameter': 0.5, 'min_through_hole_diameter': 0.3,
                      'min_hole_to_hole': 0.25, 'min_copper_edge_clearance': 0.3, 'min_silk_clearance': 0.0,
                      'min_hole_clearance': 0.25, 'min_via_annular_width': 0.13, 'min_text_height': 0.6,
                      'min_text_thickness': 0.1},
            'rule_severities': {'silk_overlap': 'ignore', 'silk_over_copper': 'ignore', 'silk_edge_clearance': 'ignore',
                                'lib_footprint_issues': 'warning', 'lib_footprint_mismatch': 'warning'},
            'track_widths': [0.0, 0.25, 0.4, 0.8, 1.2], 'via_dimensions': [{'diameter': 0.0, 'drill': 0.0},
                                                                         {'diameter': 0.6, 'drill': 0.3},
                                                                         {'diameter': 0.8, 'drill': 0.4}]}},
        'meta': {'filename': PROJ + '.kicad_pro', 'version': 3},
        'net_settings': {'classes': klassen, 'meta': {'version': 4}, 'netclass_assignments': None,
                         'netclass_patterns': muster},
        'schematic': {'legacy_lib_dir': '', 'legacy_lib_list': []},
        'sheets': [[uid('root'), 'Root']],
        'text_variables': {},
    }
    with open(pfad, 'w', encoding='utf-8', newline='\n') as f:
        json.dump(pro, f, indent=2)


# ------------------------------------------------------------------ Platine
def platine(root):
    import pcbnew
    mm = pcbnew.FromMM
    b = pcbnew.BOARD()
    b.SetCopperLayerCount(2)
    netze = {}

    def netz(n):
        if n not in netze:
            ni = pcbnew.NETINFO_ITEM(b, n)
            b.Add(ni)
            netze[n] = ni
        return netze[n]

    for t in entwurf.TEILE:
        if not t.get('auf_platine', True):
            continue
        fp = fp_laden(t['fp'])
        if fp is None:
            raise RuntimeError('Footprint fehlt: ' + t['fp'])
        fp.SetFPIDAsString(t['fp'])
        fp.SetReference(t['ref'])
        fp.SetValue(t['wert'])
        x, y, w = t['pos']
        b.Add(fp)
        fp.SetPosition(pcbnew.VECTOR2I(mm(x), mm(y)))
        fp.SetOrientationDegrees(w)
        fp.SetPath(pcbnew.KIID_PATH('/' + uid('sym', t['ref'])))
        fp.SetSheetname('/')
        fp.SetSheetfile(PROJ + '.kicad_sch')
        feld = pcbnew.PCB_FIELD(fp, fp.GetNextFieldOrdinal() if hasattr(fp, 'GetNextFieldOrdinal') else 4, 'LCSC')
        feld.SetText(t.get('lcsc', ''))
        feld.SetVisible(False)
        feld.SetLayer(pcbnew.F_Fab)
        fp.Add(feld)
        sym = lib_symbol(t['sym'])
        sprops = {k[1]: k[2] for k in kinder(sym, 'property')}
        for fname in ('Datasheet', 'Description'):
            if hasattr(fp, 'GetField') and fp.GetField(fname) is not None:
                fp.GetField(fname).SetText(sprops.get(fname, ''))
        pinname = {p[0]: p[1] for p in pins_von(sym)}
        if t.get('beschriftung'):
            # Messpunkt: Netzname daneben auf den Bestückungsdruck
            bt = pcbnew.PCB_TEXT(b)
            bt.SetText(t['beschriftung'])
            bt.SetPosition(pcbnew.VECTOR2I(mm(x), mm(y + 1.8)))
            bt.SetLayer(pcbnew.F_SilkS)
            bt.SetTextSize(pcbnew.VECTOR2I(mm(0.8), mm(0.8)))
            bt.SetTextThickness(mm(0.15))
            b.Add(bt)
        if t['ref'].startswith('FID'):
            # Passmarke: 3 x 3 mm frei von Leiterbahnen/Vias (Lötstoppöffnung 2 mm)
            k = pcbnew.ZONE(b)
            k.SetIsRuleArea(True)
            k.SetLayerSet(pcbnew.LSET.AllCuMask())
            k.SetDoNotAllowTracks(True)
            k.SetDoNotAllowVias(True)
            k.SetDoNotAllowZoneFills(True)
            k.SetDoNotAllowPads(False)
            k.SetDoNotAllowFootprints(False)
            k.SetZoneName('Passmarke ' + t['ref'])
            ol = k.Outline()
            ol.NewOutline()
            for dx, dy in ((-1.5, -1.5), (1.5, -1.5), (1.5, 1.5), (-1.5, 1.5)):
                ol.Append(mm(x + dx), mm(y + dy))
            b.Add(k)
        pins = {str(k): v for k, v in t['pins'].items()}
        for pad in fp.Pads():
            nr = pad.GetNumber()
            n = pins.get(nr)
            if n:
                pad.SetNet(netz(n))
            elif nr in pinname:
                # wie KiCad: eigenes Netz für jeden unbeschalteten Pin
                pad.SetNet(netz(f'unconnected-({t["ref"]}-{pinname[nr]}-Pad{nr})'))

    # Pico auf Buchsenleisten: Antennen-Sperrfläche und Umriss aus dem Pico-Footprint übernehmen
    if getattr(entwurf, 'PICO_FP', None):
        lib, name = entwurf.PICO_FP.split(':')
        pico = pcbnew.FootprintLoad(FPLIB + lib + '.pretty', name)
        x, y, w = entwurf.PICO_POS
        pico.SetPosition(pcbnew.VECTOR2I(mm(x), mm(y)))
        pico.SetOrientationDegrees(w)
        for z in pico.Zones():
            if z.GetIsRuleArea() and z.GetDoNotAllowTracks():
                k = pcbnew.ZONE(b)
                k.SetIsRuleArea(True)
                k.SetLayerSet(pcbnew.LSET.AllCuMask())
                k.SetDoNotAllowTracks(True)
                k.SetDoNotAllowVias(True)
                k.SetDoNotAllowZoneFills(True)
                k.SetDoNotAllowPads(True)
                k.SetDoNotAllowFootprints(False)
                k.SetZoneName('Pico-Antenne')
                k.Outline().Append(z.Outline())
                b.Add(k)
        for g in pico.GraphicalItems():
            if g.GetLayer() == pcbnew.F_SilkS and g.GetClass() != 'PCB_TEXT':
                n = g.Duplicate()
                n.SetParent(b)
                b.Add(pcbnew.Cast_to_BOARD_ITEM(n) if hasattr(pcbnew, 'Cast_to_BOARD_ITEM') else n)
        tp = pcbnew.PCB_TEXT(b)
        tp.SetText('Pico W / Pico 2 W')
        tp.SetPosition(pcbnew.VECTOR2I(mm(x - 8.89), mm(y - 30)))
        tp.SetTextAngleDegrees(90)
        tp.SetLayer(pcbnew.F_SilkS)
        tp.SetTextSize(pcbnew.VECTOR2I(mm(1.2), mm(1.2)))
        b.Add(tp)

    # vorgegebene Leiterbahnen (gesperrt)
    for eintrag in getattr(entwurf, 'VORROUTEN', []):
        netzname, breite, punkte = eintrag[:3]
        sperren = eintrag[3] if len(eintrag) > 3 else True
        pos = []
        for pt in punkte:
            if isinstance(pt[0], str):
                pos.append(b.FindFootprintByReference(pt[0]).FindPadByNumber(pt[1]).GetPosition())
            else:
                pos.append(pcbnew.VECTOR2I(mm(pt[0]), mm(pt[1])))
        for p0, p1 in zip(pos, pos[1:]):
            t = pcbnew.PCB_TRACK(b)
            t.SetStart(p0)
            t.SetEnd(p1)
            t.SetWidth(mm(breite))
            t.SetLayer(pcbnew.F_Cu)
            t.SetNet(netz(netzname))
            t.SetLocked(sperren)
            b.Add(t)

    for netzname, vx, vy in getattr(entwurf, 'VIAS', []):
        v = pcbnew.PCB_VIA(b)
        v.SetPosition(pcbnew.VECTOR2I(mm(vx), mm(vy)))
        v.SetWidth(mm(0.6))
        v.SetDrill(mm(0.3))
        v.SetNet(netz(netzname))
        b.Add(v)

    # Umriss
    ecken = [(0, 0), (entwurf.BREITE, 0), (entwurf.BREITE, entwurf.HOEHE), (0, entwurf.HOEHE)]
    for (x0, y0), (x1, y1) in zip(ecken, ecken[1:] + ecken[:1]):
        s = pcbnew.PCB_SHAPE(b)
        s.SetShape(pcbnew.SHAPE_T_SEGMENT)
        s.SetStart(pcbnew.VECTOR2I(mm(x0), mm(y0)))
        s.SetEnd(pcbnew.VECTOR2I(mm(x1), mm(y1)))
        s.SetLayer(pcbnew.Edge_Cuts)
        s.SetWidth(mm(0.1))
        b.Add(s)

    # GND-Flächen auf beiden Lagen
    for lage in (pcbnew.F_Cu, pcbnew.B_Cu):
        z = pcbnew.ZONE(b)
        z.SetLayer(lage)
        z.SetNet(netz('GND'))
        z.SetIsRuleArea(False)
        z.SetMinThickness(mm(0.2))
        z.SetLocalClearance(mm(0.3))
        z.SetPadConnection(pcbnew.ZONE_CONNECTION_THERMAL)
        z.SetThermalReliefGap(mm(0.3))
        z.SetThermalReliefSpokeWidth(mm(0.4))
        z.SetAssignedPriority(0)
        ol = z.Outline()
        ol.NewOutline()
        for x, y in ecken:
            ol.Append(mm(x), mm(y))
        b.Add(z)

    # Beschriftungen (Klemmenbelegung, LEDs)
    for text, x, y, h, w in getattr(entwurf, 'SIEBDRUCK', []):
        bt = pcbnew.PCB_TEXT(b)
        bt.SetText(text)
        bt.SetPosition(pcbnew.VECTOR2I(mm(x), mm(y)))
        bt.SetTextAngleDegrees(w)
        bt.SetLayer(pcbnew.F_SilkS)
        bt.SetTextSize(pcbnew.VECTOR2I(mm(h), mm(h)))
        bt.SetTextThickness(mm(0.15 if h >= 1.0 else 0.12))
        b.Add(bt)

    # Text auf der Bestückungsseite
    tx = pcbnew.PCB_TEXT(b)
    tx.SetText(entwurf.TITEL)
    tx.SetPosition(pcbnew.VECTOR2I(mm(29), mm(30)))
    tx.SetLayer(pcbnew.F_SilkS)
    tx.SetTextSize(pcbnew.VECTOR2I(mm(1.2), mm(1.2)))
    b.Add(tx)

    pfad = os.path.join(ZIEL, PROJ + '.kicad_pcb')
    b.BuildConnectivity()
    pcbnew.ZONE_FILLER(b).Fill(b.Zones())
    pcbnew.SaveBoard(pfad, b)
    return pfad


def felder_abgleichen():
    """Wert und LCSC der vorhandenen (gerouteten) Platine aus entwurf.py übernehmen, ohne sie neu zu erzeugen."""
    import pcbnew
    pfad = os.path.join(ZIEL, PROJ + '.kicad_pcb')
    b = pcbnew.LoadBoard(pfad)
    for t in entwurf.TEILE:
        if not t.get('auf_platine', True):
            continue
        fp = b.FindFootprintByReference(t['ref'])
        if fp is None:
            raise RuntimeError(t['ref'] + ' fehlt auf der Platine (Footprint-Änderung: neu erzeugen und routen)')
        if fp.GetFPIDAsString() != t['fp']:
            raise RuntimeError(f"{t['ref']}: Footprint {fp.GetFPIDAsString()} != {t['fp']} (neu erzeugen und routen)")
        fp.SetValue(t['wert'])
        fp.GetField('LCSC').SetText(t.get('lcsc', ''))
    pcbnew.SaveBoard(pfad, b)


def main():
    os.makedirs(ZIEL, exist_ok=True)
    footprints_schreiben()
    root = schaltplan()
    projekt()
    if '--nur-felder' in sys.argv:
        felder_abgleichen()
    elif '--nur-schaltplan' not in sys.argv:
        platine(root)
        projekt()  # SaveBoard kann die .kicad_pro überschreiben
    print('erzeugt in', ZIEL)


if __name__ == '__main__':
    main()
