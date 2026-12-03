# web-try: walk of the web app's demo (3 Dec 2026)

Branch `web-try`, from `review-fix-26`. Job budget 30 calls. No change to `web/`: the walk found no fault with a plain cause.

## How the walk runs
`tools/web-walk.js` (committed, 95 lines; no new dependency): `timeout 400 node tools/web-walk.js OUTDIR [/usr/bin/chromium] [1280|390]`.
It starts headless Chromium with `--remote-debugging-port=0`, drives it over node's own `WebSocket` (as `tools/mockup-shot.js` does), opens `web/index.html` as a file URL at 1280x800, then 390x844, clicks Try the demo, Ask for control, Allow, waits for the capability bits (up to 12 s), and visits each of the 21 sections. It does the section's first harmless button (read, clear or draw), then records: console errors and warnings, uncaught exceptions, failed loads, page wider than window, elements past the right edge outside a scroll box, clipped text, overlapping controls. It prints one JSON line per section and width, and a viewport screenshot per visible section into OUTDIR (scratch, never committed). A DevTools call with no answer in 20 s is logged as a fault, not a hang. A full run takes about 2 to 3 minutes. My last run: `/home/user/.claude/jobs/8d7d82b5/tmp/wt-walk/run6.log`.

## Sections by width (last run, same at both widths unless noted)
| Section | 1280 | 390 |
|---|---|---|
| no-serial, no-secure | hidden (Chromium has Web Serial, secure file URL): ok | same |
| access, operator | ok (already allowed, so Ask and Allow are gone) | ok |
| Frequency and settings, Spectrum and waterfall | ok | ok (screenshot read: nothing cut off) |
| cw, koch, ft8, sstv, wefax, js8, dec, sats, dsp, log, settings, panel | ok | ok |
| channels | ok | ok (the table scrolls inside `.ch-wrap`; the walk lists it as past the edge, a false alarm) |
| gps, keys | hidden in the demo (see below) | same |

Not faults, the walk's own doing: the file inputs (Import CSV, Import repeater list, Restore) show as "text cut off" (Chromium's own file-input box); Koch's "AudioContext was not allowed to start" warning (the click is script-made, not a user gesture); `Page.captureScreenshot` giving no answer in 20 s on 2 to 5 rows per run, a different row each time (headless frame stall; the walk goes on).

## Faults left, with the reason
1. **Keys section never shows in the demo**: `keys-ui.js` shows it only if the radio has `K.CAP_CRYPT`, and `demo.js`'s caps leave it out, so the owner can't try key slots in the demo. Fix is a feature (the demo would have to answer the key commands): design choice.
2. **GPS section never shows in the demo**: the demo's caps have no `O.Cap.GPS`. Same kind of gap.
3. **Sporadic uncaught `InvalidStateError` from `ctx.drawImage` in `addWaterfallRow` (`web/app.js:290`)**, "canvas element with a width or height of 0". Seen in 2 of 4 full runs, only while a screenshot was taken with `captureBeyondViewport` (which resizes the viewport); gone in the last run after that option went. Cause not shown to be a page fault, so no fix. If it is ever seen outside the walk, guard the function with `if (!w || h < 2) return;` after `fit(cv)`.
4. The CelesTrak fetch (Satellites, Fetch) was not pressed: it is a network call, and the walk presses List only.
5. Not checked: touch behaviour, the tuning drag and PTT hold, and the dark theme (the walk runs in light).

## Tests
`node --test web/test/`: 134 tests, 134 pass, 0 fail, before and after (no change to `web/`).

## Next
- Decide on items 1 and 2 (owner's choice: add the key and GPS commands to the demo, or leave them for the real radio).
- Optional: a dark-theme pass (`Theme` button) and a press-and-hold PTT walk step.

## demo-caps (branch `demo-caps`, 3 Dec 2026)
1. Keys: demo claims crypt and hop caps; KEY_LIST, KEY_SET (net name and key id kept, master dropped), KEY_CLEAR; Settings group "Crypt and hop" (items 140-143) drives CRYPT_STATE and HOP_STATE. Tests `web/test/demo-caps.test.js` (4: set, list, Crypt on and off, clear, refusals, KeysPage on the demo). `settings.test.js` counts changed 41 to 46 items, 6 to 7 groups (the demo menu grew).
2. GPS: demo claims the GPS cap; stream 6 gives a fix each second (made-up spot in the Atlantic, moving time, 7 to 10 satellites), rate 0 one fix. Tests `web/test/demo-gps.test.js` (2).
3. `addWaterfallRow` returns when width is 0 or height under 2. Not reachable from a test (needs a page canvas).
Finding: `oproto.js` CONTROL_TYPES lacks KEY_SET and KEY_CLEAR (protocol.md says control); the demo checks control itself. Not changed.
Node: 141 tests, 141 pass (134 before), after the coordinator's 4698652 (KEY_SET and KEY_CLEAR need control, a test holds `needsControl` to `docs/protocol.md`). Walk, coordinator, 3 Dec 10:35 UTC: 21 sections at 1280 and 390, Keys and GPS show at both, no console error or uncaught exception; only the known items above, and screenshot timeouts at 1280 while a merge check loaded the machine.
