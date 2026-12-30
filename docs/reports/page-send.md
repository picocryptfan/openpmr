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
- **F5:** a start counts once UPDATE_BEGIN goes out. A link lost before it ends with "Nothing was written": once 8 s have gone by since the writer began; if the link is back sooner, the start is tried again.
- **F6** is left: lift and press again.
- **The two rows `j.log` lost were the test's fault.** It took the connector's word of the run before for the new one, and cleared the made-up radio's run before its stop came. With that radio slowed by 0.02 s a message the old steps lose the same two rows and the new ones none (`race.log`).
- **Broken copy 6** hung because its test had no end: with nobody there the writer waits for the cable for ever. The test ends after 20 s now, and every copy runs under `timeout`. Cargo's failure in `h.log` is the one the last broken copy gives, built in the same folder just before; on a clean build it passes.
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
All on **79a083040**, the commit Dashboard can try. Later commits change this file alone.

| Run | Right | Failed |
|---|---|---|
| cargo (`openpmr-link`, `openpmr-connector`) | 234, 4 ignored | 0 |
| `webview.py` | 66 | 0 |
| web | 1003 | 0 |
| layout: 1280x568, 1280x624, 980x600, 390x844 | 200 cases | 0 |
| `run.py` whole | 618 | 0 |
| broken copies of what this job added | 18 caught | 0 missed |

A 19th copy, the connector's PTT off just after the radio ended the page's key-up, goes unnoticed alone: the next press sends one itself now. Without both, a row fails. The earlier job's 22 copies ran on older commits (`m.log`); its 13 (`--listen-only`) was missed and needs no row, as `firm_radio` asks the same `whole()` again. 6, 16, 18 and 21 ran again here. Logs: `~/.cache/tmp/page-mend-5/` (`z.log`).
## For the security reader, first
1. `page_ptt`, `finger`, `page_off` and `used`: can any order of messages key the radio after a hold has ended?
2. `begin` in `update.rs`: STATE_GET, then UPDATE_BEGIN. A key-up between the two is the radio's to refuse.
3. `near_rule`: all but `KEYS` and `UPDATES` goes to the radio. `stop` and `beacon`: a Stop changes a setting now.
4. `page-update.md`, its own five.
## Next
1. Dashboard tries the commit named above on the made-up radio, by finger and by mouse.
2. `master` is not merged in: after #567. It brings the radio's half of M2 (a KEYER clip ends at any stop).
3. Before a send on a real radio with TX lock off: an image that has 7fc727120, or KEYER left alone.
