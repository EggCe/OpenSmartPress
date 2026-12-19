/*
 * sw.js - Begleiter: Service Worker, hält die App für den Offline-Betrieb im Cache
 *
 * tools/begleiter_bauen.py setzt VERSION (Prüfsumme aller Dateien) ein: eine neue Fassung legt einen neuen Cache
 * an, der alte wird beim Aktivieren gelöscht. Abrufe: erst das Netz (höchstens 3 s, Antwort aktualisiert den Cache),
 * sonst der Cache – online kommt so jede neue Fassung sofort an, am Schießstand ohne Netz läuft die App aus dem Cache.
 * Die Lose liegen nicht hier, sondern in der IndexedDB (weiche.js).
 */
const VERSION = "__VERSION__";
const CACHE = "begleiter-" + VERSION;
const DATEIEN = ["./", "index.html", "stil.css", "sprache.js", "weiche.js", "begleiter.css", "manifest.webmanifest",
  "icon.svg", "icon-192.png", "icon-512.png", "beispiel.wza"];

self.addEventListener("install", e => {
  e.waitUntil(caches.open(CACHE).then(c => c.addAll(DATEIEN)).then(() => self.skipWaiting()));
});
self.addEventListener("activate", e => {
  e.waitUntil(caches.keys().then(k => Promise.all(k.filter(n => n.startsWith("begleiter-") && n !== CACHE)
    .map(n => caches.delete(n)))).then(() => self.clients.claim()));
});
function ausDemNetz(req) {
  const ac = new AbortController(), zeit = setTimeout(() => ac.abort(), 3000);
  return fetch(req, { signal: ac.signal, cache: "no-cache" }).then(r => {
    clearTimeout(zeit);
    if (r.ok && new URL(req.url).origin === self.location.origin) {
      const kopie = r.clone();
      caches.open(CACHE).then(c => c.put(req, kopie));
    }
    return r;
  });
}
self.addEventListener("fetch", e => {
  if (e.request.method !== "GET") return;
  e.respondWith(ausDemNetz(e.request).catch(() =>
    caches.match(e.request, { ignoreSearch: true }).then(r => r || Response.error())));
});
