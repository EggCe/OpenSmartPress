/*
 * sw.js - companion: service worker, keeps the app in the cache for offline use
 *
 * tools/build_companion.py fills in VERSION (checksum of all files): a new version creates a new cache, the old one
 * is deleted on activation. Requests: the network first (at most 3 s, the answer updates the cache), otherwise the
 * cache – so every new version arrives at once when online, and at the range without network the app runs from the cache.
 * The batches are not kept here but in the IndexedDB (router.js).
 */
const VERSION = "__VERSION__";
const PREFIX = "companion-", OLD_PREFIX = "begleiter-";      // caches of older versions are deleted too
const CACHE = PREFIX + VERSION;
const FILES = ["./", "index.html", "style.css", "language.js", "router.js", "companion.css", "manifest.webmanifest",
  "icon.svg", "icon-192.png", "icon-512.png", "example.wza"];

self.addEventListener("install", e => {
  e.waitUntil(caches.open(CACHE).then(c => c.addAll(FILES)).then(() => self.skipWaiting()));
});
self.addEventListener("activate", e => {
  e.waitUntil(caches.keys().then(k => Promise.all(k.filter(n => (n.startsWith(PREFIX) || n.startsWith(OLD_PREFIX)) && n !== CACHE)
    .map(n => caches.delete(n)))).then(() => self.clients.claim()));
});
function fromNetwork(req) {
  const ac = new AbortController(), timer = setTimeout(() => ac.abort(), 3000);
  return fetch(req, { signal: ac.signal, cache: "no-cache" }).then(r => {
    clearTimeout(timer);
    if (r.ok && new URL(req.url).origin === self.location.origin) {
      const copy = r.clone();
      caches.open(CACHE).then(c => c.put(req, copy));
    }
    return r;
  });
}
self.addEventListener("fetch", e => {
  if (e.request.method !== "GET") return;
  e.respondWith(fromNetwork(e.request).catch(() =>
    caches.match(e.request, { ignoreSearch: true }).then(r => r || Response.error())));
});
