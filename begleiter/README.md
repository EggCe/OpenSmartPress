# Companion for the shooting range ("Begleiter")

*Deutsch: [README.de.md](README.de.md)*

**Status: phases 1–3 done – the companion opens batches offline, has a range view for the phone and exports the
additional data. Not yet tried on a real phone.**

Address (after the first deployment from `main`): `https://eggce.github.io/OpenSmartPress/`

The companion is a web app for the smartphone (Android and iPhone). You take a batch to the range on the phone,
look at curves and statistics offline, enter velocities, flyers and remarks per round, import the chronograph data
(e.g. Garmin Xero), and at home you play the notes back into the batch on the Pico.

## Workflow

```
At home (WLAN)                   At the range (offline)              Back home (WLAN)
Phone opens the press page →     Companion: "Open batch" → .wza      Companion: "Export additional data"
Batch → "Archive" (.wza)         curves, A/B/reject classes,         → los_NNNN_zusatz.json
downloads to the phone           per round MV, flyer, remark,        Press page: "Import additional data …"
                                 chronograph CSV                     → three-way merge → batch on the Pico
```

The press data never changes at the range; only the additional data (`zusatz.json`) does, so only that goes back.
Re-importing the whole `.wza` would create a second batch (the archive import always makes a new one).

## Design decisions

- **Web app (PWA) instead of a native app:** one code base for Android and iOS, no app store, and the analysis of
  the press page (`src/web/seiten/presse.h`) is reused instead of rewritten.
- **Hosted on GitHub Pages, not on the Pico:** offline use and installing need a secure context (HTTPS);
  `http://opensmartpress.local` is not one. The app is static code only – batches stay on the phone.
- **No direct connection companion ↔ Pico:** an HTTPS page may not fetch from `http://` (mixed content). The return
  path is a file, uploaded on the Pico's press page. Robust, and it needs no firmware support beyond what exists.
- **Reuse instead of rewrite:** a build script (`tools/begleiter_bauen.py`) takes the HTML/JS out of
  `presse.h`, `webstil.h` and `sprache.h` and adds a fetch shim that answers `/sitzungen`, `/sitzung/index`,
  `/sitzung/presse` and `/sitzung/zusatz` from IndexedDB; device-only parts (pressing, settings, simulation, log)
  are hidden. `/cmd`, `/presse/status`, `/presse/roh`, `/zeit` get empty answers.

## Android and iPhone

| Topic | Android (Chrome) | iPhone (Safari) | Handling |
|---|---|---|---|
| Install | "Install app" prompt | Share → "Add to Home Screen" | short hint per system in the app |
| Offline | yes | yes (iOS ≥ 11.3) | service worker |
| Open `.wza` | file picker → Downloads | file picker → Files | no `accept=".wza"` (iOS greys unknown extensions out); check the header instead |
| "Share → Companion" | possible (`share_target`, installed PWA) | not supported | optional extra; the file picker works everywhere |
| Export | download or share menu | share menu | `navigator.share({files})`, fallback download |
| Storage | persistent | Safari clears website data after 7 days unused; home-screen apps are exempt | `navigator.storage.persist()`, hint on iOS if not installed; the `.wza` can always be opened again |

## Additional data file (return path)

Written by the companion, read by "Import additional data …" in the batch list of the press page.
Name: `los_NNNN_zusatz.json`. UTF-8 JSON:

```json
{
  "typ": "waegezelle-zusatz",
  "v": 1,
  "los": { "id": 7, "erstellt": 1765380000, "name": ".308 Win 175 gr", "n": 42 },
  "exportiert": 1765466400,
  "basis":  { "...": "zusatz.json as it was in the archive" },
  "zusatz": { "...": "zusatz.json after the range" }
}
```

- `los`: identifies the batch. `erstellt` = `SitzungMeta::erstellt` (Unix time, from `meta.bin` in the archive;
  `/sitzungen` reports it as `et`). The press page looks for the batch with this creation time (the number may have
  changed through an archive import; with several matches the name decides); with `erstellt = 0` (Pico had no
  clock) number + name must match. `n` (presses) is informative.
- `basis` / `zusatz`: the format of `zusatz.json` (load data `lad`, sorting `sort`, next case `nh`, MV unit `ve`,
  per press number `p` = `{h, v, c, f, b}`, see the README) plus the range data of the companion:
  `stand` = `{datum, ort, waffe, dist [m], temp [°C], druck [hPa], wind, notiz, gruppen: [{n, g, b}]}` (group: cartridge
  numbers as text "1-5,7", group size [mm] centre to centre, remark). Further keys are allowed; the press page keeps
  unknown keys.
- **Merge** (`zZusammenfuehren()` in `presse.h`), per leaf field (objects are descended, arrays and values are
  leaves): changed only in the file → taken; changed only on the Pico or not at all → Pico value stays;
  changed differently on both sides → conflict, the dialog lists them and asks whether the file or the Pico wins.
  A field removed in the file is removed on the Pico (if the Pico still had the old value).
- The result must fit into `SITZUNG_ZUSATZ_MAX` (16 KB); photos therefore stay on the phone.

## Files and build

| File | Purpose |
|---|---|
| `weiche.js` | loaded before the press page: answers its Pico requests from IndexedDB (`wz_begleiter`, one record per batch with the unchanged `.wza`), reads the `.wza`, opens/replaces batches, exports the additional data file, registers the service worker |
| `leiste.html` | companion bar (open batch, export, install, hints); inserted after `<main id="oben">` |
| `begleiter.css` | hides the device-only parts of the press page by their ids |
| `sw.js` | service worker: network first (max. 3 s), else cache – works offline at the range |
| `manifest.webmanifest`, `icon*.svg/png` | installable app |
| `beispiel.wza` | example batch (copy of `tests/ppc2785.wza`): opened once while the device holds no batch (localStorage `wz_beg_beispiel`); once deleted it does not come back |
| `dist/` | build output (git-ignored) |

```
python tools/begleiter_bauen.py                       # -> begleiter/dist/
python -m http.server -d begleiter/dist 8000          # http://localhost:8000/ (secure context: offline + install work)
```

The press page itself is not copied by hand: every build takes the current `presse.h`, `webstil.h` and `sprache.h`.
Things to keep in mind when changing the press page: new Pico routes it fetches need an answer in `weiche.js`
(otherwise 404), renamed ids of device-only cards must be updated in `begleiter.css`, and new companion texts need a
`WOERTER` entry (`tools/sprache_pruefen.py` also checks `leiste.html` and `tx("…")` in `weiche.js`). CI
(`.github/workflows/begleiter.yml`) builds on every push and publishes `main` via GitHub Pages (once: repository
settings → Pages → Source "GitHub Actions").

Opening a batch again (same creation time and name, e.g. after pressing more cartridges at home) replaces the
archive; additional data changed in the companion is carried over with the same three-way merge (`zZusammenfuehren()`).
Batches can be renamed and deleted in the companion (only on the phone); deleting single cartridges or creating
batches is refused.

## Phases

1. **Return path on the Pico** – done: "Import additional data …" with three-way merge, unknown keys in
   `zusatz.json` are kept, `/sitzungen` reports the creation time `et`.
2. **Companion as viewer** – done: `.wza` reader, fetch shim, build script, service worker + manifest, GitHub Pages
   from CI, export of the additional data file (share menu, else download), install hint for iPhone, persistent
   storage request.
3. **Range view** – done: view "Schießstand" (companion only, start view): current cartridge with class, sorting
   value and its curve over the others, MV entry (Enter = save and next), flyer button, remark, back/next, order by
   cartridge number, case number or class, "only without MV"; velocity per class (n, mean, SD, ES); range data and
   groups (cartridges, group size, MOA from the distance, MV and classes of the group); chronograph import. The range
   data also goes into the analysis CSV.

Testing: Android on the own phone; the iPhone items (file picker, share export, storage) once on any iPhone.
