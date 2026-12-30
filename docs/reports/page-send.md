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

## A firmware written while the radio sent (page-mend-4)
- **It was the made-up radio.** Its answer to a start left out whether it sends (`writer.c`, `w_ask`: all zeros), so it never refused for that. The connector knows of a send only from what the radio pushes, and such a word can be lost: two threads wrote to a port that doesn't wait (31 and 32 broken frames in 400 key-ups before, 0 after). Which frames were lost on `e8f67ec09` is not known.
- **The radio refuses** at the start and again at the end of its notice (`fu_why` in `firmware/fwupdate/fwupdate.c`). Host tests: `test_serupd.c` ("transmitting: 1"), `test_fwupdate.c`, `test_fwupdate_glue.c` ("keyed in the notice: refused, reason 1"); all three pass. The made-up radio asks the same `fu_why` now.
- **Mended in the connector and the page too (`aef048050`):** the connector asks the radio for its state just before each start, and starts nothing when it sends or doesn't say; the page starts nothing while its state says so. New rows: the word lost, keyed as the start gets there, keyed in the notice.

## Other mends (page-mend-4)
- **A dead key (`318029ab1`):** with the radio left in its own writer, "Update the radio" was there and did nothing. `webview.py` had hidden that by tapping the next key unseen.
- **Wrong words (`2a134fc2a`):** a page opened while the connector writes said "Nothing was written". It now follows the update to its end.
- **Out of sight on the cable (`c7ecebb96`):** Text's field and Send, and Pictures' Arm, were cut off at the tablet's sizes; JS8's tools took two rows. On a phone with large text the TX lock's words take two lines (`bbebc1607`).
- **The layout check** had stopped at the cable's sizes, as its door looked for the bar "left on". It follows `near_rule` now, and asks that each key that sends is in sight.
- **Tests:** a flash read near its end took the made-up radio 180 ms, and it refused sectors 10 and 11 (`0af6e001b`); the settings row left VOX on; the page's question came later than one look; the row "nothing that sends" was from before this branch; a "hand" on the radio's key was none, so that key-up ended at once (page_taps).
- **`#ch-restore`** is Restore's file field in Channels, which `webview.py` uses. Nothing in `tools/` ever named it: dropped.

## What has run
| Run | Commit | Right | Failed |
|---|---|---|---|
| `firm_refused` | bbebc1607 | 30 | 0 |
| cargo | bbebc1607 | 233 | 0 |
| web | 2a134fc2a | 1002 | 0 |
| layout: 1280x568, 1280x624, 980x600 (lock at 800 too), 390x844; day and night | 2a134fc2a | 200 cases | 0 |
| `run.py` whole | 2a134fc2a | 602 | 2, both page_taps, under load; mended since, not run again |
| `webview.py` | e443e45b7 | 62 | 1, the dead key; mended since, not run again |
| broken copies 0 to 5 of 22 | bbebc1607 | 6 caught | 0 missed |

The connector's code is the same from `bbebc1607` on. Cargo failed once on `2a134fc2a` (230 right, 1 failed: the row for the model's mark) while the broken copy without that mark was built in the same folder; it is queued again, alone. **Waiting for a merge check,** logs in `~/.cache/tmp/page-mend-4/`: `i.log` (`webview`, `web` on 318029ab1), `m.log` (broken copies 6 to 21), `h.log` (cargo, after them), `j.log` (`run.py` whole on 66f66f316).

## For the security reader, first
1. `page_ptt`, `finger`, `page_off` and the word `key`: can any order of messages key the radio after a hold has ended?
2. `begin` in `update.rs`: STATE_GET, then UPDATE_BEGIN. A key-up between the two is the radio's to refuse.
3. `near_rule`: all but `KEYS` and `UPDATES` goes to the radio. `stop` and `beacon`: a Stop changes a setting now.
4. `page-update.md`, its own five.

## Next
1. Read the four logs. `webview` must be 63 right, `run.py` 0 failed, no copy MISSED; else mend. Again: `TREE=$PWD/clone2 bash go.sh LABEL STEP...` there.
2. Tell Dashboard's session: `sends_on`, `note`, the text on starts, the Update page. `link-stops` has the radio's half of M2 and L1.
