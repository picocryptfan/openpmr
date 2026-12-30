# page-face: the Radio page's new layout

Branch `page-face`, from `page-send` (fc833cd92). Four passes so far, each stopped at its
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
- `tools/face-check.js` also holds item 7's standing checks. On a copy with nothing beside the sheet to take the touch and with 40 px keys it failed 21 of 60.

## Where I chose

- 146520 fits as kHz and as Hz, and the brief's rule (Hz or kHz "if exactly one fits") then gives nothing. It is read as kHz, as the radio's own entry does; the key says "Tune 146.520 MHz, typed in kHz".
- Zero in has no message on the link. It sends the radio's 7 key held, the one key here that presses the radio's.
- Outside tuner opens a sheet with the tuner's own Tune and Stop, so a tune still starts only from that click.
- Channel lists the channels the page has read, and holds the scan's choices. The link does not say whether the radio is in channel mode, so the key shows "List", not "Off".
- From away the Mode key changes the sideband only.

## Tests

- On 653739b73, the last code commit of the third pass: all of `web/test`, the files left out before included: 1171 passed, 0 failed; `tools/face-check.js`: 178 checks, 0 failed.
- On f749662d9 (second pass; the same files left out): 930 passed, 0 failed; `tools/face-check.js` on b66aa0953's code: 178 checks, 0 failed, twice.
- On 27104046f: 929 passed, 0 failed, in `web/test` without `stop-random`, `stop-empties`, `stop-takes-back`, `serial-update`, the `stock*` files and `layout-jobs`, which were not run.
- New: `web/test/facekeys.test.js`, 6 tests. Six broken copies each failed it: a hold lost, a key with nothing behind it, silence without control, VFO while transmitting, kHz taken as Hz, a digit that can't be deleted.
- Changed: `dash-held.test.js` expects Log in the bar from away, because the bar has it now.
- `tools/layout-check.js` was not run. Its rules describe the old layout (the menu, `sb-rx`, the waterfall's full width) and will fail until they are changed.

## Third pass: how busy the page is

`tools/page-busy.js`, 30 s, demo radio, 1280x568, both pages at the same moment, processor time of the main thread in per cent; load of the computer 3.3 to 6.7. Old is fc833cd92, new is 0443c4803.

| | Run 1 | Run 2 | Run 3 | Middle | Drawings a second |
|---|---|---|---|---|---|
| Old | 16.5 | 22.4 | 20.2 | 20.2 | 3 to 12 |
| New | 5.2 | 6.9 | 7.6 | 6.9 | 25 to 26 |

- So a third of the old page's time, where half was asked. The demo radio's own work is in both.
- The old page drew less than it asked for: headless Chromium 155 gave it a frame up to a second late. Its figure is thus low, not high. The same stalls are the likely reason for the first pass's spread (3 to 33); that wasn't checked. Whether a real screen or the tablet's page view stalls too is not known: a look at the tablet would settle it.
- What took the time: `fall.js` and `app.js` asked for the canvas's size at every spectrum row, hidden pages included, and each question made the browser work out the whole page's style.
- `fall.js` (ebdc7ffa2): the waterfall is copied once a line, on whole pixels, and sleeps by a timer between lines, 24 drawings a second; the curve is drawn with it. While tuned or zoomed it moves at every frame. The fine lines (I/Q on the cable) are drawn at every frame as before.
- The others (0443c4803): FT8, JS8, Text, CW and Pictures don't write their meter line while hidden, and write the last one when opened; the tape draws only when it changed.
- A test changed with the brief's rule: `fall.test.js` wanted the waterfall to land between pixels at each frame; it now wants whole lines, evenly. New tests: no empty frame, one copy a line, a hidden page not drawn. All three failed on the old code (ca593197c).
- `steady` in `lists.js` (the guard of keys that send) no longer reads where a key stands while its page is hidden; the answer there was already "nowhere".

## Third pass: the look

- All nine pages at the five sizes, night and day, measured by a script for keys under 44 px, words cut and anything past the edge; looked at by eye: 1280x568, 820x1180 by day, 390x844. In that first set CW, Text, Channels and Log had wrong addresses and showed Radio; they were taken again at 1280x568 and 390x844 only.
- Mended (76278e3aa): the phone's Keys key stood in the head of every page and pushed it onto two lines (a fault of the second pass); a phone's fields, tabs and small keys were 40 px high; the file fields had the browser's own key. Text's "My call" row touched the edge (653739b73, not looked at again).

## Fourth pass: the old layout out (99c1b40d1, 2e89d7ac0)

- `page-send` (5ad6648e1) merged in first, no conflict (ea36bbfee); the stop, hold and lock tests on that merge: 191 passed, 0 failed.
- Gone: the menu and `menu.js`, the light-or-dark key in the bar (it is under This app), the strip's buttons, its sheets and its status lines, the second set of meters, the frequency box, the keys around the screen with the drawn knob, the list at the side, the bar on top. 157 lines of dead styles went by a script that drops a selector only when nothing makes its id or class.
- The controls the sheets borrow stand in one hidden place, `#fk-store`. The frequency and the S-meter are the same two parts at every width, the phone too, and each reading is written once.
- The keyboard's map is `keyAction` in `facekeys.js`: F1, F2, F3, F6, F9, F10, digits, [ and ], Escape. Digits and a tap on the frequency open the pad on every page now, not on Radio only. Enter no longer opens the menu; 1 to 9 no longer pick a tile.
- One control key (`#dash-ctl`), in the bar; on a phone beside the transmit key with TX lock. Connect radio and Try the demo stand on every page while no radio is connected, then on Connection.
- Faults this mended: in our own app, Settings, Front panel was empty off a phone (its keys went into the hidden old place); the bar's names were almost invisible in our own app by day; Close in Settings was 40 px high.
- Not touched: `Sender`, `halt()`, `barred`, `ontalk`, the PTT handling. The transmit key is not moved. The panel is no longer drawn again when the window crosses the phone's width, so the test that a held PTT key is let go there became one that no such redraw exists.
- Tests taken out with what they tested: `menu.test.js`, the drawn knob, the sheets' buttons, the status line, the line that said why the Mode list was shut (the key says it now). New: the keyboard's map; one frequency and one meter, no old copy.
- Looked at by day: Radio, CW, Front panel and the settings list at 390, 1280 and 820 wide; the phone's bottom row and the bar without a radio again after their mends (2e89d7ac0).
- On 2e89d7ac0, the last code commit: `tools/face-check.js` 178 checks, 0 failed; all of `web/test` 1153 passed, 1 failed: `serial-update.test.js` line 354 (a link timeout while other jobs ran), which this job did not touch; the file alone, run again: 58 passed, 0 failed. On f432ae24c all of `web/test`: 1154 passed, 0 failed.

## Next, in this order

1. Remove what is left of the old styles that the new ones override: the script finds only names nothing makes. The rules from "dash-frame" to "look-build-4" and those on `data-held` still hold some.
2. `tools/layout-check.js` and `tools/layout-door.js` to the new face (they still click `dash-menu`, `sb-rx`, `sb-power` and read `m-sig`, `freq`), with the standing checks of the brief's item 3, and `.ch-wrap` at 800x600 over the cable. `tools/web-smoke.js` (lines 59 to 84) and `app/connector/tests/webview.py` (lines 652 to 654) use the same old names. None of these four were run; they will fail until changed.
3. The rest of the look: CW, Text, Channels and Log at 1280x800, 1366x768 and 820x1180; every colour theme; not connected; from away; the transmitting head. The script is `~/.cache/tmp/page-face/p4/looks.js OUT SIZES LOOKS MODE` (MODE cable, away, none or tx).
4. The manual's app chapter (08: the bar, the Radio dashboard, the front panel, Menu and pages), CHANGELOG, hidden settings if a control went; then the draft pull request to `page-send`.
