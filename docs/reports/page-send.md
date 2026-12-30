# Our page inside Dashboard sends, on the cable (29 Dec 2026)

Branch `page-send`, onto `page-mend`. On the cable the page may what the app's own window may. What keeps the radio from sending is the radio's own: TX lock, TX range, its protections. Nothing was keyed on a radio.
## What changed
- **The connector lets on** every message but the encryption keys (0xA0 to 0xA2) and what writes the firmware (0xB6 to 0xBC; the connector itself does that): `near_rule`, `SHUT` in `app/connector/src/page.rs`. Gone with it: the refusals of the five rows and RS-232 CAT, "nothing changes while something was left on" (also for Dashboard's own tuning), the finger for what can't be undone, the rows of a newer firmware, no changes while the radio sends. `--listen-only` and from away: as before. FLASH_READ (0xBD) and UPDATE_GET pass on the cable, for the backup.
- **The page shows** every page but Connection, Update and Keys; Spots and WSPR are back, and all send boxes, the transmit key, the front panel's turning keys.
- **TX lock** has a key in the bar at the foot (`#tx-lock`), on every page, in the app's own window too. Off takes a second tap within 3 s; on ends what is sent, then sets the lock.
- **Split, XIT, a repeater's shift:** Hold to talk goes out, the page's and Dashboard's. The page shows "TX" and the frequency beside the dial then, as the app did already (`#txfreq`).
## How a send ends (`page_ptt`, `finger`, `page_ends`, `page_tick`)

| What | Ends |
|---|---|
| Hold to talk, by a finger or the left mouse button | the page's PTT off; `down` false; another touch; 1 s after Dashboard's last `down`; 1 s after the page's last repeat (the hub); Stop; Dashboard shows another of its pages; the page opens anew, says BYE or gives control back; Dashboard gone |
| FT8, JS8 and its replies, a text, a picture, WSPR, TUNE | its own stop; Stop; the page opens anew, says BYE or gives control back; Dashboard gone; 3 s after its last word while the radio sends |
| After a key of the front panel | the same, by every stop there is, since nobody can tell what the key started |

- Only what the page started ends with the page. A Stop ends everything, the tuner now too (`all_stops`).
- **Connector killed, cable out:** the radio alone. The simulated radio ends a held key after 1 s and the rest with its session.
## Defaults chosen, for the owner or the review
1. **Between two sends** Dashboard pings every 5 s only, so a waiting FT8, JS8 or WSPR run ends after 10 s of silence, not 3.
2. **A tapped send isn't tied to a new `press`:** Enter in a send box, or on a key that has the focus, still starts one there. Dashboard's rule is that nothing but a finger or the mouse starts a transmission; for a held key it holds now, for these it is the owner's to decide.
3. **VOX, the beacon rows, the KISS TNC, PTT by RTS and RS-232 CAT stay on** when the page or Dashboard goes: they are settings of the radio, as in the app. A Stop turns the APRS beacon off when something is being sent; a page that closes doesn't. Part 3 of `page-full.md` lists "a beacon" among the taps; read here as the WSPR beacons.
4. **Going to another page of Dashboard's** ends a held key, not a tapped send.
5. Dashboard's Hold to talk still says no outside what the PMR-171's filters cover (`sends`), as before.
## For the reviewer
- `touched` (a finger for a firmware start) still takes the `down` beside the page's own words for a finger. With the mouse's button let go outside the window that can be old. Not changed: no review has named it.
- `page_ptt`: PTT off from the page is only that, plus the end of Dashboard's own key-up. The page's red key sends the other stops itself (`link.js`, `stopAny`).
- `page_ends` tells the hub BYE from the page's client: `end_session` stops what that client started. A text counts as running until its stop. PACKET has no stop of its own beyond PTT off, and isn't counted as started.
- **When the connector is killed** the real firmware ends, with the port: PTT, a tune the link started, a picture, a WSPR run (read, not tried). Whether FT8, JS8 and a text end is not known. The simulated radio ends them because it was written so.
- A start after which Dashboard falls silent at once: the 3 s count from the start of the sending, so it can last 3 s more than the last word.
## After the first review (page-mend-2)
The review: `~/.local/state/openpmr/reviews/review-page-send.md`. M1: the page lets go when its own repeat is a second late (`oproto.js`, the app too). M3: the TX lock's question is dropped when the radio or its lock changes, and a send the page doesn't know of is stopped too. M4: `sends_on` in `state`, and the note at the press. L2: a send started by a front-panel key reads "the radio itself". L3: the beacon in `stop`. The bar "left on" is out: VOX and the like can be turned on in Settings there, as in the app.
## After the second review (page-mend-5)
The review: `~/.local/state/openpmr/reviews/review-page-send-2.md`. In 40f3949ee, but for the one-second rule in 56e956f78; rows in the commits between.
- **F1:** a hold starts only while Dashboard says `down: true`, and once for each `press` (`used` in `page.rs`, in place of `over`). It lasts over another page that opens and over the cable out and in. A press refused because Dashboard's own key sends is used up too. The page's word `key` is gone. Inside Dashboard the space bar does nothing and a line says so; the list of keys and the manual say it; the app's own window is as before.
- **Found on the way, 56e956f78: the one-second rule didn't hold.** Dashboard puts the last `press` and `down` beside all the page sends, and that counted as the finger's word. With the mouse out of the window and its button down, the page's repeats held the key on past Dashboard's silence. Only Dashboard's own repeats count now. The row before had let the page fall silent too.
- **F2:** the page's first press after the radio ended Dashboard's key-up sends. Beside the patch: that PTT off waits while something else sends.
- **F3:** a second tap on TX lock within 0.5 s of the first counts for nothing.
- **F4:** Dashboard's Stop turns the APRS beacon off only while the radio sends or a key is held. Between two beacons it stays on, so Stop there doesn't end the beacon: the manual says to turn it off in Settings.
## What had run before page-mend-6
On **79a083040**: cargo 234 (4 ignored), `webview.py` 66, web 1003, layout 200 cases at four sizes, `run.py` 618, nothing failed; 18 broken copies caught. A 19th, the connector's PTT off just after the radio ended the page's key-up, goes unnoticed alone.
## For the security reader, first
1. `page_ptt`, `finger`, `page_off` and `used`: can any order of messages key the radio after a hold has ended?
2. `begin` in `update.rs`: STATE_GET, then UPDATE_BEGIN. A key-up between the two is the radio's to refuse.
3. `near_rule`: all but `KEYS` and `UPDATES` goes to the radio. `stop` and `beacon`: a Stop changes a setting now.
4. `page-update.md`, its own five.
## A stop from anywhere ends what the page still holds (page-mend-6, point 1)
Notes of page-mend-3 and 4, on the Update page and on a firmware written while the radio sent: this file at 9e265c398.
**The fault** (Dashboard measured it): after its Stop the rest of a CW text went on the air again. The page hands the words over one by one, and nobody told it. **`master` has it too:** its `cw.js` and `nbems.js` were the same; with master's sender the radio's own PTT let 22 characters more out (13 wpm, a press of 0.1 s).
**The mend** is 6409fa328 (`stop-empties` for `master`: 7a8d8c3a0, its tests to 63e369158). Three things tell the page, and any of them drops what it holds, takes back starts that wait, and sends the radio's clear behind it, for a word already on its way (`halt` in `link.js`, `cwHalt` in `app.js`):
1. **The hub** (`tell_stop`) hands each stop of a client, or its own, to this computer's other clients, in the stop's own bytes. An older page ignores them.
2. **The radio's words:** PTT_STATE off by a protection, the timer, the operator or a lapse; TX lock turned on; control gone; a refusal.
3. **The radio's queue against the clock** (`Sender.radio`, `offAir`): the firmware doesn't say that its own PTT, or another program, dropped a text. Characters gone sooner than the keyer can key them were dropped, and so were those held as it went off the air. A queue run dry by a late word took its time, and goes on.

| Feeder | What it holds | Who ends it, and how it was tried |
|---|---|---|
| CW text, contest, presets | words, in the page | all of the above: `stop-empties.test.js` (5 speeds, a stop every 0.13 s of a text), seven stops in `webview.py` |
| NBEMS form | pieces, in the page | the same three; `stop-empties.test.js`; not in the web view |
| RTTY and PSK, Olivia, Hell | nothing: the radio has the text whole | the radio; a start on the wire has its stop sent behind it (test) |
| FT8, FT4, JS8, WSPR | nothing: the radio's runs | TX gone, a refusal or its PTT ends the run (`fx_run.c`, `js8_run.c`, `wspr_tx.c`); a trip or its PTT turns JS8's replies off. Read, not tried |
| Pictures | rows, given as the radio asks | after its stop it asks for none, and a row starts nothing. Read |
| A-CALL, beacon texts | nothing | a clear, its key or TX lost ends the run (`pmr171_acall_glue.c`). Read |
| Voice files (KEYER) | nothing | end at any stop only with 7fc727120, which `master` has and this branch hasn't |
| Tuner | nothing | the page never starts a tune again by itself. Read |
| Connector | no start | its key-up goes with every stop (`unkey`); its waiting changes are dial and rows alone |

- **Not seen by the page:** a stop by a program on another link (Bluetooth, LAN) in the gap before a late word, with under about 0.7 s of text left in the radio. Nothing on this cable says that it came. The end of that is one bit in the firmware's TEXT_STATE: for the coordinator to decide.
- **Changed tests:** `nbems.test.js` had a radio that was empty with room in the middle of a form and went on, which is the fault itself; it now holds one character. `stop-random.test.js` follows `app.js`'s new line.
- **`by`** (Dashboard's nets, beta 14): the words are in `design.md` with what hangs on them, and `dash-page.test.js` fails when one changes. A tapped send always comes after a touch, which Dashboard counts at `down`, so its net doesn't cut one off. **Enter in a send box or on a key has no touch:** started so after a Stop, it is cut off until the next touch. Point 7 ends that.
### What has run for it
On **33f499d83**, the commit Dashboard can try: `webview.py` 85, cargo 235 (4 ignored), `run.py` page_held 86, page_stops 13, page_taps 135, no failure. Web 1012, 0 failed, on 2ead4b492; later commits change tests in `app/` alone. Not run since: layout and `run.py` whole.
On `stop-empties` 63e369158: cargo 339 of 341. `cut_off_it_has_to_be_paired_again_at_home` and `cutting_off_takes_the_tick_off_every_device` failed (the line, not the hub), passed in the run before and pass alone. 17 web test files on 7a8d8c3a0: 265, 0 failed. Its merge check hasn't run.
**Before the mend:** all 8 tests of `stop-empties.test.js` fail on `master`'s page. The new rows of `webview.py` against the page as it was: not run (`f.sh`), a merge check came first. **Found, not touched:** when two programs here each start a text before the radio has answered the first, the hub forgets the second one's (`send_seen`, `retain`), and doesn't stop it when that program goes.
## Next: page-mend-6, points 2 to 10, none begun
The brief: `~/.local/state/openpmr/briefs/page-mend-6.md`. Runs: `~/.cache/tmp/page-mend-6/w.sh LABEL COMMIT STEP...`.
- **2:** `mousedown` on a key, tick or radio button in `.view`, while a text field there has the focus and `data-held` is set: `preventDefault`, so nothing moves. Needs real mouse events in `webview.py`.
- **3:** the lock's row is known in `link.js` (`TX_LOCK`): keep its value there, refuse a start in words. In `sim_radio.py` CW text refuses by it now; PTT and the others not yet.
- **4:** note the time of each `page` message with `data` in `page_said`, and end by it in `page_tick`. The page's PING goes every 2 s (`pttTick`), from a worker; every 0.5 s with `t.whole` would do. Measure it hidden first.
- **5:** `pttHeld` in `app.js` and `used`/`down` in `page.rs` are the places to look. **6:** `finger`: `touched` only when `own`; `tap()` in `webview.py` must then say the touch itself.
- **7:** Enter or Space since the last `pointerdown`, with `t.whole`: refuse each start (`startOf`, TUNER_CTL, KEY) and `cwQueue`, but not a text's later pieces. **8:** `connector.json`. **9, 10:** as in the brief; #567 is on `origin/master` now, so `master` comes in before the last proof.
