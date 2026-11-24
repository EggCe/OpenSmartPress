"""Minimaler S-Ausdruck-Leser/-Schreiber für KiCad-Dateien (Symbolbibliotheken, Schaltplan)."""
import re

_TOKEN = re.compile(r'\s*(?:(\()|(\))|("(?:[^"\\]|\\.)*")|([^\s()"]+))')
_BS = chr(92)  # Backslash


class Sym(str):
    """Unquotiertes Atom (Schlüsselwort, Zahl)."""


def _entquoten(s):
    aus, i = [], 0
    while i < len(s):
        if s[i] == _BS and i + 1 < len(s):
            nxt = s[i + 1]
            aus.append({'n': '\n', 't': '\t'}.get(nxt, nxt))
            i += 2
        else:
            aus.append(s[i])
            i += 1
    return ''.join(aus)


def lesen(text):
    stapel, aktuell = [], []
    pos = 0
    while True:
        m = _TOKEN.match(text, pos)
        if not m or m.end() == pos:
            break
        pos = m.end()
        auf, zu, s, atom = m.groups()
        if auf:
            stapel.append(aktuell)
            aktuell = []
        elif zu:
            fertig = aktuell
            aktuell = stapel.pop()
            aktuell.append(fertig)
        elif s is not None:
            aktuell.append(_entquoten(s[1:-1]))
        else:
            aktuell.append(Sym(atom))
    return aktuell[0] if len(aktuell) == 1 else aktuell


def _atom(x):
    if isinstance(x, Sym):
        return str(x)
    if isinstance(x, bool):
        return 'yes' if x else 'no'
    if isinstance(x, float):
        s = ('%.4f' % x).rstrip('0').rstrip('.')
        return '0' if s in ('-0', '') else s
    if isinstance(x, int):
        return str(x)
    t = str(x).replace(_BS, _BS + _BS).replace('"', _BS + '"').replace('\n', _BS + 'n')
    return '"' + t + '"'


def schreiben(e, einr=0):
    if not isinstance(e, list):
        return _atom(e)
    if all(not isinstance(k, list) for k in e):
        return '(' + ' '.join(_atom(k) for k in e) + ')'
    kopf = []
    for k in e:
        if isinstance(k, list):
            break
        kopf.append(_atom(k))
    s = '(' + ' '.join(kopf)
    for k in e[len(kopf):]:
        s += '\n' + '\t' * (einr + 1) + schreiben(k, einr + 1)
    return s + '\n' + '\t' * einr + ')'


def kinder(e, name):
    return [k for k in e if isinstance(k, list) and k and k[0] == name]


def kind(e, name):
    for k in e:
        if isinstance(k, list) and k and k[0] == name:
            return k
    return None
