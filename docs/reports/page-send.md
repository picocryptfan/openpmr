# Our page inside Dashboard sends, on the cable (29 Dec 2026)

Branch `page-send`, onto `page-mend`. On the cable the page may what the app's own window may. What keeps the radio from sending is the radio's own: TX lock, TX range, its protections. Nothing was keyed on a radio.

## What changed
- **The connector lets on** every message but the encryption keys (0xA0 to 0xA2) and what writes the firmware (0xB6 to 0xBC; the connector itself does that): `near_rule`, `SHUT` in `app/connector/src/page.rs`. Gone with it: the refusals of the five rows and RS-232 CAT, "nothing changes while something was left on" (also for Dashboard's own tuning), the finger for what can't be undone, the rows of a newer firmware, no changes while the radio sends. `--listen-only` and from away: as before. FLASH_READ (0xBD) and UPDATE_GET pass on the cable, for the backup. `page-update.md` gives UPDATE_GET as 0xBC; that is UPDATE_END, and stays shut: UPDATE_GET is 0xBF (`hub.rs`, `oproto.js`).
- **The page shows** every page but Connection, Update and Keys; Spots and WSPR are back, and all send boxes, the transmit key, the front panel's turning keys.
- **TX lock** has a key in the bar at the foot (`#tx-lock`), on every page. It shows the radio's own row and turns it.
- **Split, XIT, a repeater's shift:** Hold to talk goes out, the page's and Dashboard's. The page shows "TX" and the frequency beside the dial then, as the app did already (`#txfreq`).

## How a send ends (`page_ptt`, `finger`, `page_ends`, `page_tick`)

| What | Ends |
|---|---|
| Hold to talk by a finger | the page's PTT off; `down` false; another touch; 1 s after the last word of the finger; 1 s after the page's last repeat (the hub) |
| Hold to talk by a key of the keyboard | the page's PTT off; 1 s after its last repeat. Dashboard sees no touch then |
| Both | Stop; Dashboard shows another of its pages; the page opens anew, says BYE or gives control back; Dashboard gone. Repeats that still come don't key again until a PTT off, a new touch, or 1 s without one |
| FT8, JS8 and its replies, a text, a picture, WSPR, TUNE | its own stop; Stop; the page opens anew, says BYE or gives control back; Dashboard gone; 3 s after its last word while the radio sends |
| After a key of the front panel | the same, by every stop there is, since nobody can tell what the key started |

- Only what the page started ends with the page. A Stop ends everything, the tuner now too (`all_stops`).
- **Connector killed, cable out:** the radio alone. The simulated radio ends a held key after 1 s and the rest with its session.

## Defaults chosen, for the owner or the review
1. **Between two sends** Dashboard pings every 5 s only, so a waiting FT8, JS8 or WSPR run ends after 10 s of silence, not 3.
2. **A start isn't tied to a new `press`,** though `design.md` ("What a page may start") asks for one a start: Enter and space have none, and the brief wants no refusal. Dashboard may see that as a breach of its text.
3. **VOX, the beacon rows, the KISS TNC, PTT by RTS and RS-232 CAT stay on** when the page or Dashboard goes: they are settings of the radio, as in the app. Part 3 of `page-full.md` lists "a beacon" among the taps; read here as the WSPR beacons.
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

## Field to ask Dashboard for
`state` has `hz` alone. A field for where a press goes out (say `sends_on`, in Hz, only when it isn't `hz`) would let its Radio page show it. `n.tx` in `main.rs` holds it already.

## State
- Connector built from `fa8686871`; the commits after it change tests and this report alone. On that program: `page_rules` 22 right (its row as mended in `267bfadc0`), `page_taps` 132, `page_held` 45, `page_whole` 20, 0 failed.
- On the program of `d18c8ec74`, before the last change to `main.rs` (a key-up the radio ended is noted): the link's tests 229 passed, 0 failed, 4 ignored; `page_stops` 9 right, 0 failed.
- Web tests, one file at a time, before the merge of `page-mend`: `dash-held` 7, `dash-page` 9, `dash-files` 5, `nav` 5, `red-key` 4, `text-dash` 5, `wspr-dash` 16, `ft8-dash` 5, `js8-dash` 16, `pictures-dash` 3, `cw-dash` 10, `settings-files` 14 passed, 0 failed.
- **Broken copies of the stops**, each built from the sources of `fa8686871` and run, 8 of 8 noticed. By `page_held`: the finger's lift, repeats after an end, the page's red key on Dashboard's key-up, another page of Dashboard's. By `page_taps`: silence, a page that is gone, the tuner in a Stop, a key of the front panel. No copy was made for the keyboard's 1 s, the 10 s between two sends, giving control back, or the end of the program.
- Not run: the rest of `run.py`, the firmware writer's rows after the merge, `webview.py`, the layout check, all web tests together. Not tried: Dashboard, a radio.

## Next
1. The bar "left on" (`#left-on`, `showLeft`, `leftOn`, `forDash`) can't show on the cable any more: take it out with its tests, and the row of `webview.py` that waits for it (VOX left on holds a change back), which now fails.
2. Once `heavy-hold.txt` says "released": `cd ~/.cache/tmp/page-send && setsid -w nohup bash all.sh > all5.log 2>&1 < /dev/null` (builds the last commit, four rows, the eight broken copies again), and `page_stops`. Then all of `run.py`, `webview.py`, the layout check at Dashboard's sizes.
3. The Update page and "Back to the stock firmware" inside Dashboard, only with `PageTransport.writes` (`page-update.md`, Next 3): not listed yet.
4. The keys and the update should say why in one line where they stand; now their pages aren't listed, as before.
