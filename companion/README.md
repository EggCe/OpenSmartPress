# Companion for the shooting range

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
Batch → "Archive" (.wza)         curves, A/B/reject classes,         → batch_NNNN_extra.json
downloads to the phone           per round MV, flyer, remark,        Press page: "Import additional data …"
                                 chronograph CSV                     → three-way merge → batch on the Pico
```

The press data never changes at the range; only the additional data (`zusatz.json`) does, so only that goes back.
Re-importing the whole `.wza` would create a second batch (the archive import always makes a new one).

## Design decisions

- **Web app (PWA) instead of a native app:** one code base for Android and iOS, no app store, and the analysis of
  the press page (`src/web/pages/press.h`) is reused instead of rewritten.
- **Hosted on GitHub Pages, not on the Pico:** offline use and installing need a secure context (HTTPS);
  `http://opensmartpress.local` is not one. The app is static code only – batches stay on the phone.
- **No direct connection companion ↔ Pico:** an HTTPS page may not fetch from `http://` (mixed content). The return
  path is a file, uploaded on the Pico's press page. Robust, and it needs no firmware support beyond what exists.
- **Reuse instead of rewrite:** a build script (`tools/build_companion.py`) takes the HTML/JS out of
  `press.h`, `style.h` and `language.h` and adds a fetch shim that answers `/batches`, `/batch/index`,
  `/batch/press` and `/batch/extra` from IndexedDB; device-only parts (pressing, settings, simulation, log)
  are hidden. `/cmd`, `/press/status`, `/press/raw`, `/time` get empty answers.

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
Name: `batch_NNNN_extra.json`. UTF-8 JSON:

```json
{
  "type": "opensmartpress-extra",
  "v": 2,
  "batch": { "id": 7, "created": 1765380000, "name": ".308 Win 175 gr", "n": 42 },
  "exported": 1765466400,
  "base":  { "...": "zusatz.json as it was in the archive" },
  "extra": { "...": "zusatz.json after the range" }
}
```

- `batch`: identifies the batch. `created` = `BatchMeta::created` (Unix time, from `meta.bin` in the archive;
  `/batches` reports it as `et`). The press page looks for the batch with this creation time (the number may have
  changed through an archive import; with several matches the name decides); with `created = 0` (Pico had no
  clock) number + name must match. `n` (presses) is informative.
- `base` / `extra`: the format of `zusatz.json` (load data `lad`, sorting `sort`, next case `nh`, MV unit `ve`,
  per press number `p` = `{h, v, c, f, b}`, see the README) plus the range data of the companion:
  `stand` = `{datum, ort, waffe, dist [m], temp [°C], druck [hPa], wind, notiz, gruppen: [{n, g, b}]}` (group: cartridge
  numbers as text "1-5,7", group size [mm] centre to centre, remark). Further keys are allowed; the press page keeps
  unknown keys.
- **Merge** (`mergeExtra()` in `press.h`), per leaf field (objects are descended, arrays and values are
  leaves): changed only in the file → taken; changed only on the Pico or not at all → Pico value stays;
  changed differently on both sides → conflict, the dialog lists them and asks whether the file or the Pico wins.
  A field removed in the file is removed on the Pico (if the Pico still had the old value).
- Files of an older companion (`los_NNNN_zusatz.json`, `"typ": "waegezelle-zusatz"`, `"v": 1`) can still be imported.
- The result must fit into `BATCH_EXTRA_MAX` (16 KB); photos therefore stay on the phone.

## Files and build

| File | Purpose |
|---|---|
| `router.js` | loaded before the press page: answers its Pico requests from IndexedDB (`wz_begleiter`, one record per batch with the unchanged `.wza`), reads the `.wza`, opens/replaces batches, exports the additional data file, registers the service worker |
| `toolbar.html` | companion bar (open batch, export, install, hints); inserted after `<main id="top">` |
| `companion.css` | hides the device-only parts of the press page by their ids |
| `sw.js` | service worker: network first (max. 3 s), else cache – works offline at the range |
| `manifest.webmanifest`, `icon*.svg/png` | installable app |
| `example.wza` | example batch (copy of `tests/ppc2785.wza`): opened once while the device holds no batch (localStorage `osp_cmp_example`); once deleted it does not come back |
| `dist/` | build output (git-ignored) |

```
python tools/build_companion.py                       # -> companion/dist/
python -m http.server -d companion/dist 8000          # http://localhost:8000/ (secure context: offline + install work)
```

The press page itself is not copied by hand: every build takes the current `press.h`, `style.h` and `language.h`.
Things to keep in mind when changing the press page: new Pico routes it fetches need an answer in `router.js`
(otherwise 404), renamed ids of device-only cards must be updated in `companion.css`, and new companion texts need a
`GERMAN` entry (`tools/check_language.py` also checks `toolbar.html` and `tx("…")` in `router.js`). CI
(`.github/workflows/companion.yml`) builds on every push and publishes `main` via GitHub Pages (once: repository
settings → Pages → Source "GitHub Actions").

Opening a batch again (same creation time and name, e.g. after pressing more cartridges at home) replaces the
archive; additional data changed in the companion is carried over with the same three-way merge (`mergeExtra()`).
Batches can be renamed and deleted in the companion (only on the phone); deleting single cartridges or creating
batches is refused.

## Phases

1. **Return path on the Pico** – done: "Import additional data …" with three-way merge, unknown keys in
   `zusatz.json` are kept, `/batches` reports the creation time `et`.
2. **Companion as viewer** – done: `.wza` reader, fetch shim, build script, service worker + manifest, GitHub Pages
   from CI, export of the additional data file (share menu, else download), install hint for iPhone, persistent
   storage request.
3. **Range view** – done: view "Range" (companion only, start view): current cartridge with class, sorting
   value and its curve over the others, MV entry (Enter = save and next), flyer button, remark, back/next, order by
   cartridge number, case number or class, "only without MV"; velocity per class (n, mean, SD, ES); range data and
   groups (cartridges, group size, MOA from the distance, MV and classes of the group); chronograph import. The range
   data also goes into the analysis CSV.

Testing: Android on the own phone; the iPhone items (file picker, share export, storage) once on any iPhone.
