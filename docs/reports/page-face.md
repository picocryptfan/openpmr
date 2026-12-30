# page-face: the Radio page's new layout

Branch `page-face`, from `page-send` (fc833cd92). Two passes so far, each stopped at its
context limit; the parts under Next are not done. No firmware, no Rust, no radio used.

## What is built (27104046f)

| Part | Where | State |
|---|---|---|
| The 24 keys, by model and variant; why one can't be used; the pad's rule; what became of each front-panel key | `web/facekeys.js` | done |
| Keys, sheet, pad, head's values, settings list | `web/facekeys-ui.js` | done, the phone too |
| Layout | the second `<style>` in `web/index.html` | 1280x568, 820x1180, 800x600, 1920x1080 looked at |
| Log in the bottom bar | `web/nav.js`, `BAR` | done |

- The sheet closes by Close, its own key, Escape and a touch beside it; checked in Chromium that the touch beside it left the frequency as it was. "Beside" is the picture. Another key changes the sheet at once, and the head and Hold to transmit always work.
- The keys use the page's own controls (Volume, DSP, scan, tuner and so on), borrowed by the sheet while it is open.
- TX lock: `#tx-lock` with its own code, moved among the keys on Radio, in the bar on the other pages. The transmit key is moved by style only. `Sender`, `halt()`, `barred`, `ontalk` and the PTT handling are not touched.
- F9 and F10 open Settings, since the menu is gone; F1, F2, F3 and F6 open Power, Band, Filter and Mode on the Radio page.

## Second pass

- Head (eb463ddcf): Band, Mode, Filter and Power as small keys on every page but Radio and Settings, with the same sheet. In upright or narrow windows Band and Mode only; there FT8 and JS8 show the period in place of the S-meter. Hold to transmit is 10.5rem wide on those pages, not 13rem, to make the room.
- Phone (6060fbcd0): the four keys under the frequency, and on Radio a fifth, Keys, with the rest in a sheet, 3 across, 50 px high. TX lock stays beside Hold to transmit, so the sheet has 23. A tap on the frequency opens the pad. The last tab is now Settings: a list, then a page with Back. The list has an address of its own, `settings/list`.
- A finger beside the sheet did not close it (b66aa0953): the sheet takes the touch, so Chromium makes no click, and only a click closed it. The first pass had tried it with a made-up click only.
- "Cannot read properties of null (reading 'count')" (d09a65549): `showAccess` in `web/app.js` called the list of radios at home, which is null outside our app. A refused control request had the same fault and showed nothing. The new test in `home-ui.test.js` failed on the old code with the same words.
- Scrolls: `tools/face-check.js` sweeps the sheet, the settings list and a page past both ends with real touches and the wheel, at 1280x568, 820x1180 and 390x844. Frequency, span and zoom stay as they were. The same finger on the picture does move the frequency. The old layout's zoom was not made to happen again, so what caused it there is not known.
- `tools/face-check.js` also holds item 7's standing checks. On a copy with nothing beside the sheet to take the touch and with 40 px keys it failed 21 of 60. It is not yet called by `tools/merge-check.sh`.

## Where I chose

- 146520 fits as kHz and as Hz, and the brief's rule (Hz or kHz "if exactly one fits") then gives nothing. It is read as kHz, as the radio's own entry does; the key says "Tune 146.520 MHz, typed in kHz".
- Zero in has no message on the link. It sends the radio's 7 key held, the one key here that presses the radio's.
- Outside tuner opens a sheet with the tuner's own Tune and Stop, so a tune still starts only from that click.
- Channel lists the channels the page has read, and holds the scan's choices. The link does not say whether the radio is in channel mode, so the key shows "List", not "Off".
- From away the Mode key changes the sideband only.

## Tests

- On f749662d9 (second pass; the same files left out): 930 passed, 0 failed; `tools/face-check.js` on b66aa0953's code: 178 checks, 0 failed, twice.
- On 27104046f: 929 passed, 0 failed, in `web/test` without `stop-random`, `stop-empties`, `stop-takes-back`, `serial-update`, the `stock*` files and `layout-jobs`, which were not run.
- New: `web/test/facekeys.test.js`, 6 tests. Six broken copies each failed it: a hold lost, a key with nothing behind it, silence without control, VFO while transmitting, kHz taken as Hz, a digit that can't be deleted.
- Changed: `dash-held.test.js` expects Log in the bar from away, because the bar has it now.
- `tools/layout-check.js` was not run. Its rules describe the old layout (the menu, `sb-rx`, the waterfall's full width) and will fail until they are changed.

## Main thread, `page-tap.js`, per cent busy, three runs each

| | Runs | Load of the computer |
|---|---|---|
| Before, first set | 5, 32, 25 | 4 to 6 |
| After | 19, 33, 3 | 12 to 13 |
| Before, second set | 9, 7, 7 | 9 to 11 |

The spread inside one set is wider than any difference, so these show no gain and no loss. The aim of half is not shown.
Done so far: the meters' and scale's texts are written only when they change, and the keys are drawn at most once a frame.

## Next, in this order

1. Lighter (item 4), not started: first a measure over 30 s with the rows drawn counted, load under 4. Then `nav.js`'s observers, `fall.js`'s waterfall, and views that are hidden. `keys`' `draw` still runs once a second on every page.
2. Look at each page and size (item 5). Looked at so far, by day only: FT8 and JS8, Log, CW and Channels at one or two sizes, and the phone's Radio, FT8, SWR sweep and settings list. Seen and not mended: the file fields of Log, Radio settings and SWR sweep show the browser's own "Choose File"; on a phone the Digital tabs are low for a finger.
3. The old layout out (item 6): the menu, `#face`, the number side, `.sheet-btns`, `.scr-status`, `strip-meters` and the `data-held` rules that only moved things. At 800x600 an old rule still hides the S-meter. `strip.test.js`, `menu.test.js`, `face.test.js` and `screen.test.js` describe parts of it.
4. `tools/layout-check.js` and `tools/layout-door.js` to the new face (item 7), `face-check.js` into the merge check, then the web tests listed under Tests as not run, and all of `web/test` once.
5. The manual's app chapter, CHANGELOG, hidden settings if a control went (item 8), then the draft pull request to `page-send`.
