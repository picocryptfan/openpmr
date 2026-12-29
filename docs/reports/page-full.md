# Our page inside Dashboard does what the companion app does (29 Dec 2026)
On the cable the page may do what the app's own window may; from away it is `hub::remote_rule`, unchanged, for both. Until part 3 is built and reviewed, nothing the page sends can start a transmission. **Done:** part 2.1: the connector's side (`9f355bf7b`, `bf91341c5`), and the page (`f802acb95`, `004435da5`, `e599f8f70`).
## Part 1: what there is
Lacks: **R** a rule in `page.rs`; **F** Dashboard's file windows (its beta 8, not released yet) and our keys shown; **N** the internet; **S** it starts a sending. We build all of it but where it says Dashboard.

| In the app | Inside Dashboard on the cable today | Lacks | Part |
|---|---|---|---|
| Radio: frequency, mode, filter, meters, waterfall, volume, squelch. FT8 and JS8 lists. Text, Olivia, NBEMS, CW: read; Koch trainer. Channels: read. Log and contest. This app's look | works | | done |
| Radio: watts, RF gain, noise, AGC, A/B, split, RIT, XIT, scan | works | | done |
| FT8, FT4, JS8, Olivia: start decoding, set the clock, own call and grid | works | | done |
| Pictures: receive. GPS. Satellites: slots, track | works | F to save a picture; F or N for new orbits | done; 2.2 |
| Channels: change, write, world list | works | F for a repeater list | done; 2.2 |
| Radio settings: read, change, search | works; the five rows and RS-232 CAT have only Turn off | | done |
| Front panel: its picture (A/B, split, NR and the number keys work). SWR sweep: show, compare | works | F for sweep files | done; 2.2 |
| Spots; GitHub's list of releases | hidden | N, each host named in `internet` | last |
| Backup and restore of settings and channels, CSV, CHIRP, ADIF, sweep files | hidden | F | 2.2 |
| Update: back up, write, carry on, back to the stock | hidden | R, F, the connector's own writer, `busy` at Dashboard | 2.3 |
| Update: the USB stick (`stick_*`), Linux only | hidden | its question before it formats is a window of the app's own, which the connector has not got | after 2.3 |
| Transmit key, TUNE; FT8, JS8, text, CW, picture sends; WSPR beacon; the front panel's keys (they reach every menu); the five rows that let the radio send by itself (`STARTS_TX`) | hidden; a Stop shows | S | 3 |
| SWR sweep: start one | not in the app either: `sweep-ui.js` sends nothing, and the protocol has no message for a sweep | the firmware first; S | 3 |
| Encryption keys | hidden | a sealed way past Dashboard | own job |
| Backup of a radio on the stock firmware, and putting it back | hidden | not in the app's own window on Linux either: it asks for Web Serial, and says "Use Chrome or Edge" without it | own job, both |
| Connection: port, radio at home, pairing | Dashboard's settings of the connector | | Dashboard has it |
| Other programs (`rigctld_*`); letting paired devices in (`remote_*`) | none | the connector can run the same two servers | after 2.3 |

## The way
1. **A client of its own at the hub** (`Role::Local`), like the app's window. The hub finds the answers, and ends what a gone client left on. No second list of rights beside the app's. HELLO, PING, BYE and SUBSCRIBE stay the connector's: the radio has one session, and a second HELLO ends its streams and its control.
2. **What stays different is a door for sending.** `near_rule` names the messages that can't start one. A type it doesn't know is refused until somebody has asked what it can start. Part 3 turns each refusal into "with a finger". While the radio sends, the page only reads and stops.
3. **The app's commands need no shared module.** Frames do nearly all of it. Files go by the page's own download link and file input, in the app's formats, to a place the person picks, so each program opens the other's files. None passes the connector but the firmware. With `--listen-only` and from away: no restore, no firmware, no row that makes it send.
4. **Two programs, one port:** the first keeps it, the other says so, as now. The app opens a port only at a press or after losing it itself.
5. **Encryption keys** would pass Dashboard's pipe as readable text, so their three messages stay refused. Later: a key pair of the connector's at each start, the page seals the frame to it. That keeps a key out of logs and files; it doesn't hide it from a Dashboard that is out to steal it. Until then: the companion app or the radio.

### The update: the connector writes, not the page
1. **The page** picks the firmware (its folder's, from `pack.sh`, or a file), checks it as in the app (`fwimage.js`; a stock file must be one `stockimage.js` knows) and backs the radio up. That only reads.
2. **It hands the image over:** `{"image": {"size", "sha256", "model", "release", "stock"}}`, then `{"piece": n, "data": base64}` of 40,000 characters at most, each answered by `{"piece": n}`. The connector keeps it in its own folder and checks the SHA-256 of the whole. A piece missing or wrong: nothing starts.
3. **A touch starts it:** `{"write": sha256}` with a `press` that is down or was lifted less than a second ago.
4. **The connector writes** on a thread of its own, so a `ping` is always answered: UPDATE_BEGIN, chunks with their CRC-32, UPDATE_END, and after the restart the radio's SHA-256 of what it holds. A note in its folder says what is being written; each start of the connector looks for one and carries on where the radio says it stands.

| What dies | What happens |
|---|---|
| The page, Dashboard's screen, Dashboard itself | The connector finishes, then ends |
| The connector, the cable, the computer | The radio waits for the rest while it has power. The next start carries on. Without Dashboard: the companion app, or our page in a browser, writes the whole firmware again |
| The radio's power after the erase | Only the USB stick starts it. "Leave the radio on" stands on the page the whole time |

- **USB numbers while it updates:** `5680:5740`, a serial port, as always. It goes and comes back twice, perhaps under another name, so it is looked for by the numbers. We then send `radio` with name null and "The radio restarts for its update." `0483:df11` is the chip's own updater: only FW_UPDATE opens it, which stays refused.
- **Back to the stock:** afterwards no HELLO goes out, since that firmware would read it as commands. At a logout SIGTERM ends us after 4 s (`ends` in `main.rs`): that has to wait for a flash too; how long the system then waits is not known.

### Words for `tools/radio-connector/design.md`
> | `busy` | on, why, interrupt, part. Something runs that shouldn't be cut off. `why` is one sentence for the person, `part` how far it is (0 to 1), if you know. `interrupt` false: cutting it off does harm, as with a radio's firmware half written. While it is on, say it again at least every 5 seconds. |

> - **While you are `busy`,** Dashboard asks the person, with your `why`, before Disconnect and before it closes, restarts or updates itself, and it holds off the computer's sleep. With `interrupt` false it doesn't kill you 4 seconds after `bye`. The `ping` rule stays: no answer for 10 seconds and you are killed. `busy` is over when you say `on` false, when your program has ended, or 30 seconds after you last said it, so one that hangs holds up nobody.
> - **A flash that has begun is finished, even when the input ends.** Otherwise a connector ends within 4 seconds of `bye` or the end of its input. The one exception is writing the radio's own firmware: from the erase on, the connector finishes that first, sends nothing else, and ends, 10 minutes later at the most. Meanwhile it holds the cable, and a second connector says so in its `why`. A dead battery or a pulled cable can still stop it, so there must be a way back that needs neither Dashboard nor this connector.

## Part 3: sending, the design
- `press` and `down` come from Dashboard's screen, not from the page. Each start needs a `press` higher than the last that started something, from Hold to talk or from the page.
- **Held** (transmit key, straight key, any key of the front panel): starts while `down`; ends at the lift, at a newer press, 1 s after the last repeat, when the page goes. **A tap** (FT8, JS8, a text, a picture, TUNE, the sweep, a beacon): starts while `down` or within 0.3 s after; ends when it is through, at Stop, 3 s after the last word from Dashboard.
- The hub's own PINGs would keep a tapped send alive, so the connector itself sends the matching stop after those 3 s. If the connector is killed, the radio ends a held key 1 s after the last PTT, and the session 5 s after the last PING; that a tapped send and the sweep end with the session must be measured first.
- The five rows need a `press` to turn on, none to turn off. The sweep first needs messages in the firmware: start, progress, points, an end with its reason.
- Before anything keys: an independent review, a broken copy of every guard, a death of each part at each step on the simulated radio, then the owner at the radio.

## Tests
- On `9f355bf7b`: the connector 2 passed, the link 218 passed, 0 failed. `run.py`, all cases without `--net` and `--check`: 277 right, 0 failed; `page_whole` is new, and `page_rules` tries every type on the cable against a list of its own.
- Broken copies of the rule, each built and run, and each noticed: the five rows let by, an unknown type let by, no word to Dashboard after a change of the page's, changes while the radio sends.
- `webview.py`, the page as it is with this connector: 18 right, 0 failed.
- The page, on `e599f8f70`: `webview.py` with the built connector in a real web view, 22 right, 0 failed (four are new: the settings key, VOX left on holds a change back, Turn it off, the change then goes through). Web tests: group 1 of 3 passed whole (275), `dash-page`, `session` and `hellsend` passed (22); groups 2 and 3 on that commit were still waiting for their turn.
- On `004435da5`, two expressions earlier: the layout check at Dashboard's four sizes, from away and on the cable (`1280x568d`, `1280x568c` and so on), 320 cases, 0 failures. Web tests 1068 passed, 2 failed (`hellsend`, `session`: our new lines read a transport that isn't always there); mended in `e599f8f70`.
- Not run: `check.py`, `--net`, the layout check at the app's own sizes. Not tried: Dashboard, a radio.

## Mended after the review (`page-mend`, 29 Dec 2026)
- **Stop:** the page's red key stops a key-up that Dashboard or another program holds, and says "Keyed elsewhere. Stop". A Stop, Dashboard's or the page's, always goes out, also between two sends. `red-key.test.js`, `page_stops`, `webview.py`.
- **Held back:** Hold to talk is refused where the radio would send on another frequency than the one shown: split, XIT, a repeater's shift too. Dashboard's own tuning is refused only to a mode where something left on could begin to send, by `frees` in `main.rs`. Beside the APRS beacon in FM that is the CW beacon in CW, the KISS TNC on the way to FM, and VOX on the way from CW or data to a voice mode. `dash_tunes`.
- **A finger** (`needs_finger`): memories, channels, tuner memories, satellites, restart, the rows that run something, and any change of TX lock, TX range or Watt protection. It rests on `press` and `down` in Dashboard's `page` messages as `design.md` has them (Dashboard's word: betas 6 to 8 send both): down now, or a touch less than 1 s ago; a run of channels goes on while each follows within 4 s. It proves a finger on the page, not on which key; Enter on a keyboard is refused. `page_finger`.
- **Rows** that `web/settings-table.js` didn't have when the connector was built (`build.rs`) are read, not changed. The clock's refusal every 30 s makes no line, and is no move of the radio's. A new connection inside Dashboard clears the channels, edits not written too; in the app's own window they stay, as before. The program names its commit, and `pack.sh` refuses one built from other sources.
- **The simulated radio** took a sandbox's terminal for its own port by its name, so 7 rows of `run.py` failed beside such a sandbox (`page-full-step0.md`, Tests). It asks for the device now. **Tests:** On `054444ae1`: the connector 2 passed, the link 218 passed, 0 failed; the layout check at Dashboard's sizes 320 of 320; seven web test files around the key 177 passed, 0 failed; `webview.py` 25 right, 2 failed: the channels cleared after a new connector, asked for at once (since `a177dca67` it waits up to 5 s, not run yet), and the pictures' rate, on a busy computer. All of `run.py` without `--net` and `--check` on `9c5364be1`, the same connector sources: 359 right, 0 failed. The 67 web test files that read the changed files, on `9c5364be1`: 798 passed, 6 failed, all in `face.test.js`, mended in `054444ae1` and among the seven above; not run whole since. 17 broken copies, one a guard, each noticed. Not tried: Dashboard, a radio.

## Next
0. The question to the firmware is answered, and the rule mended: `page-full-step0.md`.
1. The page, 2.1, is built. `{"up"}`'s `whole` sets `PageTransport.whole`; the root gets the class `dash-whole`, `nav.js` `dash()` draws the keys again. The second list of `.in-dash` rules in `index.html` is for listening and tuning alone, the first for always.
2. 2.2: on the cable, take the file fields and keys out of the first `.in-dash` list in `index.html` (`#ch-export` to `#sweep-csv`, and the `label:has` line), then the way in `briefs/page-full-2.md` point 2. A Dashboard before its beta 8 opens no file window: how the page tells is not known. 2.3: `app/link/src/update.rs`, a writer in the simulated radio, a death at each step.
3. Dashboard: `~/.local/state/openpmr/handoffs/page-full-asks.md`, and the owner's or its yes to the two texts above.
