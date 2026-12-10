# Companion for the shooting range ("Begleiter")

*Deutsch: [README.de.md](README.de.md)*

**Status: concept, phase 1 done (return path on the Pico). The companion app itself does not exist yet.**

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
  `http://waegezelle.local` is not one. The app is static code only – batches stay on the phone.
- **No direct connection companion ↔ Pico:** an HTTPS page may not fetch from `http://` (mixed content). The return
  path is a file, uploaded on the Pico's press page. Robust, and it needs no firmware support beyond what exists.
- **Reuse instead of rewrite:** a build script (planned: `tools/begleiter_bauen.py`) takes the HTML/JS out of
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
  per press number `p` = `{h, v, c, f, b}`, see the README). Additional keys (e.g. `stand` for range data:
  date, place, temperature, distance, groups) are allowed; the press page keeps unknown keys.
- **Merge** (`zZusammenfuehren()` in `presse.h`), per leaf field (objects are descended, arrays and values are
  leaves): changed only in the file → taken; changed only on the Pico or not at all → Pico value stays;
  changed differently on both sides → conflict, the dialog lists them and asks whether the file or the Pico wins.
  A field removed in the file is removed on the Pico (if the Pico still had the old value).
- The result must fit into `SITZUNG_ZUSATZ_MAX` (16 KB); photos therefore stay on the phone.

## Phases

1. **Return path on the Pico** – done: "Import additional data …" with three-way merge, unknown keys in
   `zusatz.json` are kept, `/sitzungen` reports the creation time `et`.
2. **Companion as viewer**: read the `.wza` in JS (layout in the README, `src/archiv.h`), build script with fetch
   shim, service worker + manifest, publish via GitHub Pages from CI; platform items from the table above.
3. **Range view**: compact phone view (current round, class, short curve, MV entry, flyer toggle, remark,
   next/back), range data (`stand`), chronograph CSV import (existing `chronoLesen()`), export of the additional
   data file.

Testing: Android on the own phone; the iPhone items (file picker, share export, storage) once on any iPhone.
