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

## The Update page inside Dashboard (page-mend-3)
- **Shown** while the connector can write the radio's firmware (`writes`), and as long as its steps are open: `writer()` in `nav.js`. `#stock-backup`, the stick's steps and GitHub's choices are hidden there. Files need a Dashboard that has them; a line says so.
- **The connector says two more things** beside `writes`: `model`, and `waits` when the radio's own writer is there and no firmware. Then there is no session: the page skips the backup and writes all the same. The image goes over ahead of the tap, again when another file is chosen.
- **Refused:** in the page, another model's firmware and no backup; in the connector, a send in hand, no finger, a file not whole; in the radio, too little supply. `webview.py` has a row for the model, the send, the supply, a cable out at a third, a page closed meanwhile, and a radio left in its writer.
- **The layout check** measures the TX lock's longer words at each size, and at 800 wide. Its "old list (`#ch-restore`)": `KNOWN` is empty and nothing in `tools/` names `#ch-restore`; what was meant is not known.
- **Tests mended:** the restore row compared bytes, but a write names empty fields too (now it compares what the channel holds); the simulated radio left orders that came together unread; `firm_refused` keyed the radio from another thread.

## What has run
- On `e8f67ec09` (`page-mend-2/d.log`): `firm_writes` 24 right, 0 failed; `webview.py` 42 right, 1 failed (the restore row above); `firm_refused` 21 right, 4 failed: **while the radio sent, a firmware was written**, and the three rows after it failed for that. On `50491e3ba` with the simulator's mend: 24 right, 0 failed. The cause is not proven: two threads wrote to the made-up radio's port at once, which can lose the frame that says it sends.
- On this job's edits, web tests of the touched files one by one: 127 passed, 3 failed; two mended, the third needs a git folder and the copy had none. `serial-update.test.js` failed one stock test once beside another run, and passed 58 of 58 alone.
- **Not seen yet on the last commit of code:** the new rows in `webview.py` have never passed (their first run stopped at the unread orders). Not tried: Dashboard, a radio.
- Queued behind a merge check, logs in `~/.cache/tmp/page-mend-3/`: `b.log` (`webview`, `firm_writes`, `layout`), then `c.log` (build, web, cargo, `firm_deaths`, `webview`, `run.py` whole). `page-mend-2/e.log` is `e8f67ec09`'s broken copies and whole runs.

## For the security reader, first
1. `page_ptt`, `finger`, `page_off` and the word `key`: can any order of the page's and Dashboard's messages key the radio after a hold has ended?
2. `near_rule`: all but `KEYS` and `UPDATES` goes to the radio. Is each writing message safe from a page?
3. `stop` and `beacon`: a Stop changes a setting now.
4. `page-update.md`, its own five.

## Next
1. Read `b.log`, `c.log` and `page-mend-2/e.log`; mend what failed, the new `webview.py` rows first. Again: `bash ~/.cache/tmp/page-mend-3/go4.sh LABEL build web cargo firm_refused firm_deaths webview whole layout` (it runs over the clone in that folder, not the worktree).
2. The worktree is behind this branch until `e.log`'s run ends: then `git pull --ff-only` in it.
3. For the security reader: the connector knows that the radio sends only from what the radio pushes. Should it ask before a firmware's start? A real radio refuses a start while it transmits (reason 1); the simulated one isn't told.
4. Tell Dashboard's session: `sends_on`, `note`, the text on starts, the Update page. `link-stops` has the radio's half of M2 and L1.
