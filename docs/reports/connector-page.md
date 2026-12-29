# Our own page inside Dashboard (29 Dec 2026)
The page (`web/`) runs inside Dashboard and speaks to the radio through `openpmr-connector`, on the cable and over the line to the radio at home. It listens and tunes. It can't send. Tried on this computer with a simulated radio and a made-up Dashboard; not yet with Dashboard itself, the tablet or a radio.

## Done
| Part | Commit |
|---|---|
| The connector's side: `app/connector/src/page.rs` | `e7dedc376` |
| The page's side: `PageTransport` in `web/link.js`, `app.js`; `pack.sh`; `"page"` in `connector.json` | `6954ac951` |
| What Dashboard measured on the tablet: the page says what it has got, workers from files, small pieces, the I/Q also with `--listen-only` | `ad47d877c` |

- **One line for two.** The page is no client of the hub, as the brief had it: two on one hub would take each other's streams and control. It speaks through the connector's own client. Each stream runs at the larger wish of the two, and Hold to talk stays Dashboard's.
- **What it may send** is decided in one place, `page_rule`: `hub::remote_rule` with sending off, on the cable too. Over the line the computer at home checks again. What it is told is what a paired device is told: no keys, no position, no DMR ID.
- **Two things beside the list.** On the cable the page may also ask for the I/Q, which makes the sharp waterfall. FT8's and JS8's lists are offered over the line, where HELLO_ACK from home doesn't name them though home sends them.
- **Coming back.** The page connects by itself. A new connector, a radio that went or a broken line is told to it at once, or it notices 7 s of silence. Back after a killed connector; 5 s after a cut line on this computer.
- **Hidden there:** what the connector or the web view refuses (the table below). There is no transmit key. If something sends, the key shows as a Stop, and works.

## Mended after Dashboard's first look (29 Dec 2026)
Dashboard ran `6543633b4` at 1280 x 568 on the pretended radio. Commits `6affa49be`, `8757997a5`, `8f95c5b35`, `79ff79576`, `2aa575986`; the check `6fabba90f`.

| Seen | Now |
|---|---|
| "USB USB", "Power 5" | "USB", and "Step 5" where the radio has steps; "5 W" only for watts |
| Waterfall 80 px high, empty columns | Spectrum and waterfall have the whole width and all the height between strip and bar. Volume, squelch and Play are behind the key Receive. In our own app too a radio without a front panel gets no columns |
| FT8's "Clear" in a second row | One row. Decode and Set clock are gone there: the connector refuses both |
| Text: a key cut off | Whole. What only sends is gone from Text and CW |
| "You have control" | "Listen and tune", wherever the radio's answer has no transmit in it |
| Settings and Menu with what can't work | Gone: Update, Encryption keys, GitHub access, Connection, SWR sweep, GPS, Front panel, WSPR, Satellites, Spots, Pictures, the radio's settings, Disconnect, Theme, writing, files in and out. Settings opens This app, which says once where the radio's settings are changed. Channels are a list to read |
| Red TX marks | Dashed, in the ink. In our own app red while on the air; inside Dashboard never |
| Mode key over "MHz" | Nothing in the band stands on anything else from 641 wide up. In a low, narrow window the signal meter goes first, then "MHz", then the period's clock |

- Found beside them: NR stood 12 px into the meter at the widths tried from 1100 to 1366; lists to choose from had the web view's own colours; FT8's list was 308 px wide in a 980 px window.
- Volume and squelch work from the page now. They are the two settings a paired device may set (`REMOTE_ROWS`), so they work in our own app at a distance too.
- The page takes Dashboard's colours from the root. If a person picks another colour under This app, that one wins, as before.
- `txstop.js`, the transmit keys and their waits are as they were. The transmit key's column takes no room inside Dashboard until the key shows as a Stop.
- One old test asked for the line "no front panel" beside the screen (`face.test.js`). It asks for it in the Front panel view now, and for nothing beside the screen.
- For the owner to say if they want otherwise: Pictures and Spots are hidden, since pictures are refused by the connector and the page reaches no internet name.

## Where the brief and the code disagree
Over the line there is no sharp waterfall. The list for paired devices has streams 1 to 5, and the I/Q is stream 7, so the computer at home refuses it. I followed the code: the page draws the 512-point spectrum there. Opening it means changing that list, `remote_caps`, `tells` and the home end's queue, a new app at home, and about 197 kB/s (1.6 Mbit/s) up from home for each device. That is a decision, not a mend.

## What it costs
Bytes a second, measured with the simulated radio:

| | Radio's frames | As lines to Dashboard |
|---|---|---|
| Cable: I/Q 214 a second (197 kB), sound 50 (25 kB), spectrum 18 (10 kB), meters | 232 kB | 311 kB |
| Line: sound (24 kB), spectrum 16 a second (9 kB), meters | 33 kB | 45 kB |
| Not shown, either road | 0 | 0 |

- Sound isn't asked for unless Play is pressed, so usually it is 33 kB less.
- When the page or Dashboard falls behind, the I/Q and the spectrum go first, then the sound; answers and decodes are never dropped. The page reports what it has got. Pictures stop at 150,000 characters on their way (half a second), sound at 400,000.
- On a thin line the home end's own order stands: words, sound, then pictures, the oldest picture first.
- The tablet was measured at 150 kB/s in 25 pieces a second. The cable's I/Q is about 260 kB/s in 50 pieces. Whether the tablet keeps up is not known; if it doesn't, pictures are dropped.

## For Dashboard
1. Build: `cd app && cargo build --release -p openpmr-connector`, then `app/connector/pack.sh FOLDER`. It makes the whole connector folder: program, `connector.json`, licence and `page/`. `page/from.txt` names the commit. It stops when `web/` or `app/` has changes in no commit.
2. The web view must allow, for `radio-page://`: a secure context, `fetch` and `audioWorklet.addModule`, a Worker from a file (`iq-worker.js`), localStorage. Your list of 29 Dec has all of them. No internet name is needed.
3. `data` is a text (base64 of whole frames) or a small object. Pass both on as they are, in order. We answer no `press` and no `down` yet: nothing here sends.
4. We use your `shown` and the page's own `visibilitychange`; either stops every stream.
5. `onback` closes an open menu, then goes back a page, and gives false on the first one.
6. The page plays no sound by itself. Its Play key says that yours comes on top.
7. Not there yet: sending, starting FT8 or JS8 decoding from the page (the radio must be decoding already), saving files, the sharp waterfall over the line.

## Tests
- On `d22cb3324`, the last code commit (look-frame `c02db730b` merged in): all of `run.py` with `check.py`, 263 right, 0 failed: the page on both roads and with `--listen-only`, a killed connector, a cut line, a pulled cable.
- `webview.py` on the same commit, the page from `radio-page://` in WebKitGTK 4.1, off screen, with the built connector and the simulated radio: 18 right, 0 failed.
- The mends, on `2aa575986`: the layout check passes in 520 cases. Four sizes are new, inside Dashboard through a made-up door (`tools/layout-door.js`): 1280 x 568, 1280 x 624, 980 x 600 and 1920 x 1000, light and dark. `webview.py`: 18 right, 0 failed. `run.py --only page`, on `79ff79576`: 58 right, 0 failed. All web tests: 1,059 passed, 0 failed; `dash-held.test.js` is new.
- All web tests on `4e880ee73`: 1,053 passed, 0 failed; `dash-page.test.js` is new. The link: 218 passed. The connector: 2 passed. Both on `0825cae01`, the same Rust code.
- Earlier runs failed. The computer was at a load of 40 on 8 cores, and the simulated radio fell behind: its checksum took most of a core, and tests counted frames against the clock. Both are mended; one run of the page cases at that load still failed three checks of time.
- "The state has hz 0" failed once in 6 runs. It reads the state in the moment after the line that says the radio is gone, and nothing of this job comes between the two.
- Broken copies of `page_rule`, each built and run. Without the list, frequency and settings frames that no paired device may send reached the radio (kinds 0x22 and 0x86), and the test named them. With the last refusal gone as well, nearly every kind did, and it named them too.

## Not checked
- Dashboard itself, the tablet, a real radio, the real app at home. Play with a speaker: this computer's GStreamer has no `autoaudiosink`. The worklet's module loads and sound frames arrive.
- JS8's list with made-up messages. Our own FT8 page between 641 and 768 wide leaves little of each message in the list; not mended.

## Next
1. Dashboard builds from this branch and the owner tries it on the tablet over the line. The app at home needs nothing new.
2. The owner's word on the sharp waterfall over the line, if they want it.
3. Sending from the page: a finger's `press` and `down`, by its own review.
