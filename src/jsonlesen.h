/*
 * jsonlesen.h - Minimaler JSON-Leser für Anfragen an den Pico (MCP / JSON-RPC, src/web/mcp_web.cpp)
 *
 * Kein Baum, kein Heap: Werte werden als Ausschnitt (Zeiger + Länge) im Originaltext gefunden. Überspringen
 * geht ohne Rekursion (nur Klammertiefe zählen), damit tief verschachtelte Anfragen den Stapel von Kern 0
 * (ca. 8 KB) nicht sprengen. Geprüft wird nur so viel, wie zum sicheren Finden nötig ist; ungültiges JSON
 * führt zu "nicht gefunden", nie zu Lesen hinter dem Ende.
 *
 * Ohne Arduino-Abhängigkeit, damit tests/host es auf dem PC prüfen kann.
 */
#pragma once

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

struct JsonSpan {
  const char *p = nullptr;
  size_t      n = 0;
};

namespace jsonread {

constexpr size_t ERROR_POS = (size_t)-1;

inline size_t skipSpace(const char *s, size_t n, size_t i) {
  while (i < n && (s[i] == ' ' || s[i] == '\t' || s[i] == '\n' || s[i] == '\r')) i++;
  return i;
}

// s[i] == '"': Index hinter dem schließenden Anführungszeichen
inline size_t textEnd(const char *s, size_t n, size_t i) {
  for (i++; i < n; i++) {
    if (s[i] == '\\') i++;
    else if (s[i] == '"') return i + 1;
  }
  return ERROR_POS;
}

// Index hinter dem Wert ab s[i]
inline size_t valueEnd(const char *s, size_t n, size_t i) {
  if (i >= n) return ERROR_POS;
  const char c = s[i];
  if (c == '"') return textEnd(s, n, i);
  if (c == '{' || c == '[') {
    uint32_t depth = 0;
    while (i < n) {
      const char z = s[i];
      if (z == '"') {
        i = textEnd(s, n, i);
        if (i == ERROR_POS) return ERROR_POS;
        continue;
      }
      if (z == '{' || z == '[') depth++;
      else if (z == '}' || z == ']') {
        if (--depth == 0) return i + 1;
      }
      i++;
    }
    return ERROR_POS;
  }
  if (c == '}' || c == ']' || c == ',' || c == ':') return ERROR_POS;
  const size_t a = i;
  while (i < n && !strchr(",}] \t\r\n:", s[i])) i++;
  return i > a ? i : ERROR_POS;
}

// Erstes Nicht-Leerzeichen des Werts ('{', '[', '"', Ziffer, ...), 0 bei leerem Wert
inline char kind(const JsonSpan &w) {
  const size_t i = skipSpace(w.p, w.n, 0);
  return (w.p && i < w.n) ? w.p[i] : 0;
}

// Wert zum Schlüssel im Objekt obj (Schlüssel nur ASCII ohne Escapes verglichen)
inline bool field(const JsonSpan &obj, const char *key, JsonSpan &w) {
  const char *s = obj.p;
  const size_t n = obj.n;
  if (!s) return false;
  size_t i = skipSpace(s, n, 0);
  if (i >= n || s[i] != '{') return false;
  i++;
  const size_t keyLen = strlen(key);
  for (;;) {
    i = skipSpace(s, n, i);
    if (i >= n || s[i] != '"') return false;          // auch '}' (leer bzw. nicht gefunden)
    const size_t e = textEnd(s, n, i);
    if (e == ERROR_POS) return false;
    const bool same = (e - i - 2 == keyLen) && memcmp(s + i + 1, key, keyLen) == 0;
    i = skipSpace(s, n, e);
    if (i >= n || s[i] != ':') return false;
    i = skipSpace(s, n, i + 1);
    const size_t we = valueEnd(s, n, i);
    if (we == ERROR_POS) return false;
    if (same) { w.p = s + i; w.n = we - i; return true; }
    i = skipSpace(s, n, we);
    if (i < n && s[i] == ',') { i++; continue; }
    return false;
  }
}

// Wert über einen Pfad von Schlüsseln, z. B. {"params", "arguments", "nr"}
inline bool path(const JsonSpan &root, const char *const *names, size_t depth, JsonSpan &w) {
  JsonSpan cur = root;
  for (size_t k = 0; k < depth; k++) {
    if (!field(cur, names[k], cur)) return false;
  }
  w = cur;
  return true;
}

inline void utf8(char *buf, size_t m, size_t &j, uint32_t c) {
  char b[3];
  size_t k;
  if (c < 0x80)       { b[0] = (char)c; k = 1; }
  else if (c < 0x800) { b[0] = (char)(0xC0 | (c >> 6)); b[1] = (char)(0x80 | (c & 0x3F)); k = 2; }
  else                { b[0] = (char)(0xE0 | (c >> 12)); b[1] = (char)(0x80 | ((c >> 6) & 0x3F));
                        b[2] = (char)(0x80 | (c & 0x3F)); k = 3; }
  if (j + k < m) { memcpy(buf + j, b, k); j += k; }
  else j = m;                                        // passt nicht: als zu lang markieren
}

// Text-Wert ohne Escapes nach puf (Nullbyte am Ende). false: kein Text oder länger als m - 1.
// \uXXXX wird UTF-8 (Ersatzpaare werden '?').
inline bool asText(const JsonSpan &w, char *buf, size_t m) {
  if (m == 0) return false;
  buf[0] = '\0';
  size_t i = skipSpace(w.p, w.n, 0);
  if (!w.p || i >= w.n || w.p[i] != '"') return false;
  size_t j = 0;
  for (i++; i < w.n; i++) {
    char c = w.p[i];
    if (c == '"') { buf[j] = '\0'; return true; }
    if (c == '\\') {
      if (++i >= w.n) break;
      c = w.p[i];
      uint32_t u;
      switch (c) {
        case 'n': u = '\n'; break;
        case 'r': u = '\r'; break;
        case 't': u = '\t'; break;
        case 'b': u = '\b'; break;
        case 'f': u = '\f'; break;
        case 'u': {
          if (i + 4 >= w.n) { buf[0] = '\0'; return false; }
          char h[5] = {w.p[i + 1], w.p[i + 2], w.p[i + 3], w.p[i + 4], 0};
          char *end;
          u = (uint32_t)strtoul(h, &end, 16);
          if (end != h + 4) { buf[0] = '\0'; return false; }
          if (u >= 0xD800 && u <= 0xDFFF) u = '?';
          i += 4;
          break;
        }
        default: u = (uint8_t)c; break;              // \" \\ \/
      }
      utf8(buf, m, j, u);
    } else {
      if (j + 1 < m) buf[j++] = c;
      else j = m;
    }
    if (j >= m) { buf[m - 1] = '\0'; return false; }
  }
  buf[0] = '\0';
  return false;
}

// Zahl (auch als Text "12", das schicken manche Agenten). false: keine Zahl.
inline bool asNumber(const JsonSpan &w, double &x) {
  size_t i = skipSpace(w.p, w.n, 0);
  if (!w.p || i >= w.n) return false;
  size_t e = w.n;
  while (e > i && strchr(" \t\r\n", w.p[e - 1])) e--;
  if (w.p[i] == '"') {
    if (e - i < 2 || w.p[e - 1] != '"') return false;
    i++;
    e--;
  }
  char buf[32];
  const size_t l = e - i;
  if (l == 0 || l >= sizeof(buf)) return false;
  memcpy(buf, w.p + i, l);
  buf[l] = '\0';
  char *end;
  x = strtod(buf, &end);
  return end == buf + l;
}

inline bool asBool(const JsonSpan &w, bool &b) {
  const size_t i = skipSpace(w.p, w.n, 0);
  if (!w.p || i >= w.n) return false;
  if (w.n - i >= 4 && memcmp(w.p + i, "true", 4) == 0)  { b = true;  return true; }
  if (w.n - i >= 5 && memcmp(w.p + i, "false", 5) == 0) { b = false; return true; }
  return false;
}

}  // namespace jsonlesen
