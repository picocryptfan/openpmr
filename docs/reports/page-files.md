# Files on the page inside Dashboard (29 Dec 2026)
`page-full.md` Next 2: backups, channels, logs, pictures and sweeps, on this computer's cable. The connector's program didn't change: files don't pass it. Dashboard asks where a saved file goes, and gives the page the one file a person picks.

## What works
| Saved | Opened |
|---|---|
| Channels as CSV, for CHIRP, and as a backup (with the settings in the same file, once they are read) | The same CSV, CHIRP's CSV, a repeater list, a channel backup |
| Settings | A settings backup, or the settings in a channel backup |
| The log as ADIF, POTA's files, a contest as Cabrillo | ADIF |
| SSTV and weather fax pictures as PNG, received forms, a sweep as CSV, the report for the developers | A sweep as CSV, satellite orbits (TLE) |

The code and the formats are the app's own, so each opens the other's files.

## How
- **Which keys:** each key that saves or opens a file has the class `saves`. One rule in `index.html` hides them all, unless the root has `dash-files`: on the cable, with `window.radioPage.files === true`, read at each connection (`app.js`, `onWhole`). On the cable without it, a line on each of those pages says "Saving and opening files here needs a newer Dashboard." From away: no files and no line, as before. Hidden there now too: Export Cabrillo, a form's Save file, the gallery's PNG and the developers' report, which showed in Dashboard until now, from away too.
- **A restore stops** at the first change that is held back (`held`, `link.js`): while the radio sends, or while something left on may send by itself. The connector refuses each change then, as before; the page no longer sends the rest after it. It says how many were set.
- **Settings:** a row that lets the radio send by itself can't be turned on there, so it leaves the list, by name. Such a row going off is sent first, then TX lock, TX range and Watt protection, which need the finger (1 s), then the rest (`forDash`, `settings.js`). The tick boxes for TX settings are the app's.
- **Mended, in the app too:** a restore's list stayed open when the radio was connected again, and could have been set on another radio once that one's settings were read. It closes now.
- **Channel edits not written** when the connection is lost are cleared inside Dashboard, as before; a line now says how many.

## Tests
- Left open by the job before, on `f83992733`: `webview.py` 27 right, 0 failed (the channels are cleared after a new connector; the pictures' rate is right on a quieter computer); the web tests that read the changed files 804 passed, 0 failed.
- On `910b609aa`: `dash-files.test.js` (new) and `dash-page.test.js` 14 passed, 0 failed. Eight broken copies of the guards, each noticed: a restore or a write of channels that goes on after a refusal, `held` missing, VOX let by, the order lost, a key and a field without the class, a finger row missing.
- On `910b609aa`, waiting for their turn on the shared computer when this was written: `webview.py` with real downloads and file fields in a real web view (new), all the web tests that read the changed files, `run.py` (the simulated radio has channels and a menu now) and the layout check at Dashboard's sizes. Until they are in, the way in and out of a real file is **not proved**. The unit `openpmr-page-files` runs them after the merge check of #526; `~/.cache/tmp/page-files/second.log` has the results, and `second.sh COMMIT NAME...` beside it runs one again.
- Not run: the layout with the "newer Dashboard" line showing.

## Next
1. **Keep channel edits over a reconnection to the same radio:** the page can't tell. HELLO_ACK has the model and the board, no number of the unit, and our firmware's USB serial number is the same in every radio (`usbd_desc.c`, `USBD_SERIALNUMBER_STRING_FS`). Missing: a number made from the chip's own id, in HELLO_ACK or in the USB serial number. That is a change of the firmware and the protocol.
2. When message 0xDD (`sweep-app`, #538) is merged in here: `page.rs` refuses it with first byte 1 (start), passes 0 and 2, with a test. Until then it is refused whole.
3. The firmware writer (`page-full.md`, 2.3), then sending (part 3).
4. Not tried: Dashboard itself, a radio, a file window on a tablet.
