# page-face: the Radio page's new layout

Branch `page-face`, from `page-send` (fc833cd92). The first of two passes: the job stopped at its context limit, with the
parts under Next not done. No firmware, no Rust, no radio used.

## What is built (27104046f)

| Part | Where | State |
|---|---|---|
| The 24 keys, by model and variant; why one can't be used; the pad's rule; what became of each front-panel key | `web/facekeys.js` | done |
| Keys, sheet, pad, head's values, settings list | `web/facekeys-ui.js` | done, wider than a phone |
| Layout | the second `<style>` in `web/index.html` | 1280x568, 820x1180, 800x600, 1920x1080 looked at |
| Log in the bottom bar | `web/nav.js`, `BAR` | done |

- The sheet closes by Close, its own key, Escape and a touch beside it; checked in Chromium that the touch beside it left the frequency as it was. "Beside" is the picture. Another key changes the sheet at once, and the head and Hold to transmit always work.
- The keys use the page's own controls (Volume, DSP, scan, tuner and so on), borrowed by the sheet while it is open.
- TX lock: `#tx-lock` with its own code, moved among the keys on Radio, in the bar on the other pages. The transmit key is moved by style only. `Sender`, `halt()`, `barred`, `ontalk` and the PTT handling are not touched.
- F9 and F10 open Settings, since the menu is gone; F1, F2, F3 and F6 open Power, Band, Filter and Mode on the Radio page.

## Where I chose

- 146520 fits as kHz and as Hz, and the brief's rule (Hz or kHz "if exactly one fits") then gives nothing. It is read as kHz, as the radio's own entry does; the key says "Tune 146.520 MHz, typed in kHz".
- Zero in has no message on the link. It sends the radio's 7 key held, the one key here that presses the radio's.
- Outside tuner opens a sheet with the tuner's own Tune and Stop, so a tune still starts only from that click.
- Channel lists the channels the page has read, and holds the scan's choices. The link does not say whether the radio is in channel mode, so the key shows "List", not "Off".
- From away the Mode key changes the sideband only.

## Tests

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

## Found on the way

- In one run of the page as it was before this job, the status line said "The page failed to show a access update: Cannot read properties of null (reading 'count')". Seen once; cause not known.

## Next

1. A phone: the 24 keys as a sheet from its Radio row. `facekeys-ui.js` draws only when `wide` matches, and the sheet's styles are in the wide block. Settings there are still the old tabs.
2. The load: a steadier measure first (longer, the computer quiet, a check that the page is really drawing), then `nav.js`'s observers, `fall.js`'s waterfall and views that are hidden.
3. `tools/layout-door.js` and `tools/layout-check.js`: rules for the new face, and the sheet's four ways to close as a standing check.
4. A scroll in the sheet or in Settings that runs out: held by `overscroll-behavior`, not yet tested with a finger.
5. Remove the old layout's rules and the `data-held` ones that only moved things; they are still there, overridden. Also the menu and `#face` markup.
6. Look at: JS8, Text, Pictures, Channels and Log under the new head; 1280x800 and 1366x768; not connected; a real transmit's head; every colour theme. Mode, Filter and Power are no longer in the head on those pages.
7. The manual's app chapter and the CHANGELOG. Then the draft pull request.
