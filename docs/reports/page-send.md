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
| Hold to talk by a finger | the page's PTT off; `down` false; another touch; 1 s after the last word of the finger; 1 s after the page's last repeat (the hub) |
| Hold to talk by a key of the keyboard | the page's PTT off; 1 s after its last repeat. Dashboard sees no touch then |
| Both | Stop; Dashboard shows another of its pages; the page opens anew, says BYE or gives control back; Dashboard gone. Repeats that still come, however late, start nothing until a PTT off, a new touch, or the page's word that a key went down (`{"key": true}`) |
| FT8, JS8 and its replies, a text, a picture, WSPR, TUNE | its own stop; Stop; the page opens anew, says BYE or gives control back; Dashboard gone; 3 s after its last word while the radio sends |
| After a key of the front panel | the same, by every stop there is, since nobody can tell what the key started |

- Only what the page started ends with the page. A Stop ends everything, the tuner now too (`all_stops`).
- **Connector killed, cable out:** the radio alone. The simulated radio ends a held key after 1 s and the rest with its session.

## Defaults chosen, for the owner or the review
1. **Between two sends** Dashboard pings every 5 s only, so a waiting FT8, JS8 or WSPR run ends after 10 s of silence, not 3.
2. **A start isn't tied to a new `press`,** though `design.md` ("What a page may start") asks for one a start: Enter and space have none, and the brief wants no refusal. `design.md` now allows both; Dashboard's session has still to be told.
3. **VOX, the beacon rows, the KISS TNC, PTT by RTS and RS-232 CAT stay on** when the page or Dashboard goes: they are settings of the radio, as in the app. Dashboard's Stop turns the APRS beacon off, as the page's does; a page that closes doesn't. Part 3 of `page-full.md` lists "a beacon" among the taps; read here as the WSPR beacons.
4. **Going to another page of Dashboard's** ends a held key, not a tapped send.
5. Dashboard's Hold to talk still says no outside what the PMR-171's filters cover (`sends`), as before.

## For the reviewer
- `page_ptt`: PTT off from the page is now only that, plus the end of Dashboard's own key-up. The page's red key sends the other stops itself (`link.js`, `stopAny`).
- `page_ends` tells the hub BYE from the page's client: `end_session` stops what that client started. A text counts as running until its stop.
- PACKET (one frame) has no stop of its own beyond PTT off, and isn't counted as started.
- **When the connector is killed** the real firmware ends, with the port: PTT, a tune the link started (`tune_owner_check`), a picture, a WSPR run (`port_closed` in `pmr171_oproto_glue.c`, read, not tried). FT8, JS8 and a text were not traced: whether they end is not known. The simulated radio ends them because it was written so.
- After the radio itself ended a key-up of Dashboard's or the page's, it takes no PTT on before a PTT off. Dashboard's next press sends that first; the page's first press after Dashboard's key-up may be refused once: read, not tried.
- A start after which Dashboard falls silent at once: the 3 s count from the start of the sending, so it can last 3 s more than the last word.

## Tests
See "State" below for what has run. New rows in `run.py`: `page_taps` (nine kinds, four ends each; five deaths), `page_held` (finger and keyboard, every end). Changed: `page_whole`, `page_rules`, `page_stops`. Removed with the rules they tested: `page_minds`, `page_finger`, `dash_tunes`. The simulated radio keys for a start, if asked (`sends`).

## After the review (page-mend-2)
The review: `~/.local/state/openpmr/reviews/review-page-send.md`. Its patches were read and changed where said.
- **M1:** the page lets go when its own repeat is a second late (`oproto.js`, the app too), and its key shows it. The connector's half is stricter than the patch: `over` has no time limit any more, and a key-up that the radio ended counts too. The patch left "lifted" and "another page" to the page alone.
- **M3:** as the patch, and: the question is dropped when the radio or its lock changes, and a send that the page doesn't know of (the radio says BUSY) is stopped too.
- **M4:** `sends_on` in `state`, in Hz, only while it isn't `hz`, and the note at the press. In `design.md`.
- **L2** as the patch: a send started by a front-panel key now reads "the radio itself". **L3** in `stop`, not in `all_stops`, which also runs when a page closes; a note says how often the beacon was on. From away the beacon stays on. **L4** in `design.md`.
- **The bar "left on"** is out, with `leftOn`, `forDash`, `BY_ITSELF`, `HOLDS_TX` in `web/` and their five tests. So VOX and the like can be turned on in Settings there and restored from a file, each with its tick, as in the app.
- **`webview.py` on `page-mend`, 4 failures, one chain:** all four ask for the name BARN in the radio after the CSV was written. The write was right: the page names the channel's flags (0x0C) after the name, and the test took the name for the record's end. Mended in the test. The rows for a page that can't send are changed to one that can.
- **Found by running, mended:** (a) `e8f67ec09`: this branch no longer called `share(true)`, so the hub never asked for the rows that could send, and **every update was refused** ("It isn't known yet..."). (b) `bd34debdd`: after the radio itself ended the page's key-up, the page's next press was refused once: the connector now sends the PTT off the radio waits for. (c) A web test on `closed()` failed since the TX lock key came in.
- **Broken copies nobody noticed:** 2 has a row now (an image past the last sector); 11 is told by its exact words, since `in_way` refuses a sending radio as well; 6 has a test in `update_tests.rs`, since the row's radio fails for good at the first start; 13 needs none: `firm_radio` asks the same `whole()` again.

## What has run
- `e1522f3cf`'s program: `page_taps` 134 right, `page_stops` 11, 0 failed. `bd34debdd`'s: `page_held` 76 right, 0 failed; the review's own rows (`late_same_finger`, `late_lifted`, `hidden`, `label`, `split`, `refused`) all ok; the link's and connector's cargo tests 231 and 2 passed, 0 failed, 4 ignored.
- `run.py` whole on `bd34debdd` was stopped in the update's rows, which come first, once (a) was seen: none of its other cases has run whole on this branch.
- Web tests together (those that touch the changed files) on `bd34debdd`: 974 passed, 1 failed, a test of this job's own with a rounding slip; mended in `fbb57491d`, that file 9 of 9 after.
- `webview.py` on `bd34debdd`: 39 right, 4 failed, all four the test's; mended in `fbb57491d`, **not run since**.
- **Not run on `e8f67ec09`, the last commit of code:** anything. Queued behind a merge check: `d.log` (build, the three `firm_` cases, `webview.py`), then `e.log` (nine broken copies, `mut8.py`; cargo; web; the review's rows; `run.py` whole).
- Not run at all: the layout check. Not tried: Dashboard, a radio.

## For the security reader, first
1. `page_ptt`, `finger`, `page_off` and the word `key`: can any order of the page's and Dashboard's messages key the radio after a hold has ended?
2. `near_rule`: all but `KEYS` and `UPDATES` goes to the radio. Is each writing message safe from a page?
3. `stop` and `beacon`: a Stop changes a setting now.
4. `page-update.md`, its own five.

## Next
1. **The Update page inside Dashboard** (`AWAY_NEAR` in `nav.js`): show `radio/update` while `PageTransport.writes`, also when `up` is false and the radio's own writer waits. `writes` goes false during the update itself, so the page must stay once its steps are open. Hide `#stock-backup` there: it wants a port. Then the backup and the whole way in `webview.py`, the manual and the changelog (words in `page-update.md`, Next 3).
2. The layout check's old list (`#ch-restore`), and "Tap again: TX lock off" at Dashboard's sizes and on a phone.
3. Read `d.log` and `e.log` in `~/.cache/tmp/page-mend-2/` (above). Again, or the layout check: `bash ~/.cache/tmp/page-mend-2/go.sh LABEL build cargo web whole webview mended layout`, each step in its own turn.
4. Tell Dashboard's session of `sends_on` and the changed text on starts. `link-stops` has the radio's half of M2 and L1.
