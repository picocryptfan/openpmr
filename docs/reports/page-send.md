# Our page inside Dashboard sends, on the cable (29 Dec 2026)
Branch `page-send`, onto `page-mend`. On the cable the page may what the app's own window may. What keeps the radio from sending is the radio's own: TX lock, TX range, its protections. Nothing was keyed on a radio. What the two reviews before found, and page-mend-3 to 5: this file at 87729bb41.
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
3. **VOX, the beacon rows, the KISS TNC, PTT by RTS and RS-232 CAT stay on** when the page or Dashboard goes: they are settings of the radio, as in the app. A Stop turns the APRS beacon off when something is being sent; a page that closes doesn't. Part 3 of `page-full.md` lists "a beacon" among the taps; read here as the WSPR beacons.
4. **Going to another page of Dashboard's** ends a held key, not a tapped send.
5. Dashboard's Hold to talk still says no outside what the PMR-171's filters cover (`sends`), as before.
## For the reviewer
- `page_ptt`: PTT off from the page is only that, plus the end of Dashboard's own key-up. The page's red key sends the other stops itself (`link.js`, `stopAny`).
- `page_ends` tells the hub BYE from the page's client: `end_session` stops what that client started. PACKET has no stop of its own beyond PTT off, and isn't counted as started.
- Security, first: `page_ptt`, `finger`, `page_off`, `used` (can any order of messages key the radio after a hold has ended?); `begin` in `update.rs`; `near_rule`.
- **When the connector is killed** the real firmware ends, with the port: PTT, a tune the link started, a picture, a WSPR run (read, not tried). Whether FT8, JS8 and a text end is not known. The simulated radio ends them because it was written so.
## A stop from anywhere ends what the page still holds (page-mend-6, point 1)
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

- **Not seen by the page:** nothing now with a radio that counts its stops (TEXT_STATE's last byte, from `stop-empties`); with older firmware a stop on another link in the gap before a late word.
- **`by`** (Dashboard's nets, beta 14): the words are in `design.md` with what hangs on them, and `dash-page.test.js` fails when one changes. A tapped send always comes after a touch, which Dashboard counts at `down`, so its net doesn't cut one off. **Enter in a send box or on a key has no touch:** started so after a Stop, it is cut off until the next touch. Point 7 ends that.
## Page-mend-7: points 2, 3, 4, 6, 7 and 8 (30 Dec 2026)
First `stop-empties` came in, to 4cb9106d9, by two merge commits (8 files in conflict; its side taken for the stop). With it came the SWR sweep, which transmits: the connector counts its start as the page's, and ends it with the page.

| Point | Commit | What |
|---|---|---|
| 2, the first press on Send | 42fe39c11 | `keepField` in `nav.js`: a press on a key leaves the field its focus, and the click takes it away before the key acts, so the field's `change` still comes first |
| 3, TX lock | 55b6f1f47 | `barred` in `link.js`: with the lock known to be on, no start leaves the page, by `send`, `request` or the held key; the words are at the key and in the top line. Every stop goes out. The pretended radio refuses each way of sending: PTT_STATE off, 1 and 2; ERROR 9 with 2 |
| 6, `touched` | 64e6a386d | only the screen's own touch message counts for a firmware start |
| 7, the keyboard | a96ccf969 | inside Dashboard no start follows a key of the keyboard, a front-panel key and a beacon's row included, until a finger or the mouse is used; a text's later pieces go on. The app's own window is as before. The manual says it |
| 8, `run` | 199f84c2e | `./openpmr-connector` |
| 4, the page's process gone | ba15daa53 | while something the page started runs, the connector asks it once a second (`beat`), and the page answers; 5 s of silence end it, 10 s between two sends |

- **Measured for 4** (WebKitGTK, off screen): 24 of 24 asked were answered with the page hidden for 25 s, in less than 0.01 s. It answers a message and needs no timer, so a slowed timer doesn't matter. Hidden for longer than 25 s was not tried. The page's process killed: the radio off after 4.6 s.
- **TX lock's refusal** leaves out JS8's automatic replies and a beacon's row: they are settings, and the radio decides.
## Page-mend-8: the rest, and tests for the stop (30 Dec 2026)
`stop-empties` to 44b69e7a7 came in first (18495a77c).

| Point | Commit | What, and what failed before |
|---|---|---|
| Tests for the stop | 277286619, tests only | seven lines that nothing noticed when broken, each with a test that fails without it. All seven were still in the code and none may go. The wait after a clear matters only when STATE comes later than TEXT_STATE |
| 3, the TX lock's key | fa5921bd3 | on a phone's width it stands beside Hold to transmit, on every page; the empty band on top is gone |
| 9, the looks | 5b28f425c, 5accb5936 | all that was named, and what the rule found besides: at 980 and 1280 wide too FT8's Slot lay under Enable TX, at 980 JS8's stations were cut. A row or table that goes on past the edge fades out there (`data-more`) |
| 9, the rule | 7e1fa0cf3, 5accb5936 | `looks` in `tools/layout-door.js`, at 800x600 and 360x601 too: before the mends 119 failures |
| 2, its row | c0320aacc, 5accb5936 | `webview.py` presses where the page does move (601 high), and `layout-check.js` at 800, 980 and 360 wide by mouse and by a finger's touch (Chromium). Without `keepField` all 8 presses at 800 and 980 land beside the key |
| 5, the press after a cut-off hold | 84bcfc336, 3bbfe809a | ours, beta 14 doesn't settle it: tried in the web view, hidden or not, the button let go out of the page's sight. WebKit then tells the next press as a move of the pointer with the button's number (0), and the page waited for a press. It counts now, and so does its end; a move alone has no number. `hold.test.js` |
| The space bar (added 30 Dec) | 8957edbd7 | `radioPage.ontalk`, as the brief says; `design.md` has it for Dashboard. A hold it refused, or that anything ended, starts nothing until `ontalk(false)`. While a finger has the key it starts nothing. `hold.test.js`, 5 tests; the rows in `webview.py` are written and **not run yet** |
- **2 at 360 wide:** the page makes no room under a field there, so nothing jumps, with or without the mend. A real touch in WebKitGTK was not tried: an event made by hand crashed the test's own web view, twice.
- **Not mended:** on a phone's width keys are 40 px high (44 is the rule for touch, 52 inside Dashboard at the other sizes): nobody named it.
### What has run, and next
- On 3bbfe809a's files: the web tests that read the page or `link.js`, one file at a time: 739, 0 failed (`stop-takes-back` and `serial-update` left to the proof). The seven broken copies of the stop: all caught (277286619). On c3e8c77b5's files layout-check's looks, dark, 4 pages at 5 sizes: pass; the run at ten sizes was on 7e1fa0cf3, its findings mended since.
- **Not run: the whole proof (10).** Started on 3bbfe809a, it waits for a merge check: `~/.cache/tmp/page-mend-8/proof.sh 3bbfe809a y`. Counts in `y.log`, the broken copies (1, 3, 4, 5, 6, 7 and the space bar) in `y-broken.log`, `y.done` at its end. The hold's probe with the mend: `probe5.log`; every 'second' press must say keyed True.
- **Next:** read those three; mend what they show; put the counts here; then the reader (transmit and security) takes the delta since 40f3949ee. `ontalk` and the press told as a move are new ways to a key-up: read them first.
