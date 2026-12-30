# A stop from the computer ends what the computer started

Branch `link-stops` (#550). First part in 7fc727120, second part (after the transmit review) in a377308dd, with `master` merged at e95f641f4 (no conflict). No radio, nothing keyed, no firmware build. It touches transmit, so a second transmit reader follows.

The rule: a person's touch starts TX, and it stops when either side dies. What a hand starts at the radio goes on.

## What it does
- **A stop from the app** (PTT off, or the stop of a send) ends a KEYER clip or its loop, whoever started it, as it already ended a WSPR beacon.
- **A run that a front-panel KEY started** notes that KEY's port: FT8, FT4, JS8, a KEYER clip or loop, and now A-CALL, the CW beacon and an SWR sweep. It ends when the port closes, goes silent (5 s) or loses control. `runs_gone` also ends it when a session ends and a new one begins in one pass. The sweep and a tune have no such call for control given back and taken again in one pass.
- **A KEY on its way** (F2). A stop from the KEY's own link takes it back out of the scan, the double press's wait and the screens' queue (`Pmr171Keys_LinkForget`), and it gets ERROR 7. The stops are PTT off, control given back, and the stop of a send, a tune, a sweep or a scan. A key held by hand is left alone. The same now happens when the link itself goes: before, a pressed key could still act after that.
- **F1**: KEYER refuses a KEY whose link is gone, so it never keys. **F4**: a refused KEY leaves the note of a hand's loop alone. **F3**: JS8's automatic replies end with their link's session. All three are the review's patch, read and taken.
- **The knob turned from the app** now counts as the app's on a screen. Before, it counted as a hand's, so a beacon turned on with it would have stayed.
- The screens say why. A-CALL: "Stopped: its app is gone". CW beacon: "CW beacon off: its app is gone". KEYER: "stopped by the app".

## The CW beacon turned on by the app's setting message
It already ended with that link: `bc_start` notes the port of the settings message and `ct_poll` asks for its control on every pass. The one gap was a session that ends and begins in one pass, closed by the same `Pmr171CwText_LinkGone`.

## Everything that can key TX by itself later
| What | When the link goes |
|---|---|
| FT8, FT4, JS8 runs, WSPR beacon, KEYER | end, by message or KEY |
| JS8 automatic replies | go off with the link that set them; F3 closed the one-pass gap |
| A-CALL, CW beacon | end: this job |
| SWR sweep | by message: ended already; by KEY: this job |
| Tune | ends (`tune_owner_check`, `streams_off`), by message or KEY |
| Typed CW, RTTY, PSK, Hell, Olivia | ended already by lost control; the one-pass gap closed here |
| SSTV picture | an armed one goes at HELLO, BYE and a closed port; it is sent only on a PTT |
| APRS frame from the app | ends at lost control; one frame |
| KISS frame | queued or on the air, ends when its port closes |
| The link's PTT | ends (opctl) |
| **APRS beacon** (`APRS_INT`) | **nothing ends it.** A stored setting, whoever set it |
| **VOX** and its level | **the setting stays on.** It keys only on sound from the computer |
| KISS TNC, PTT by RTS, RS-232 CAT, USB control | stored settings; each lets a program or a cable key |
| Scan, hop, satellite | no TX request of their own in the search for `Request_TxOn` |
| The old keyer macros (F1 to F3) | not in this radio's build |

Not mended: the APRS beacon and VOX. Both are saved settings, and ending them would change what the user saved. That is the owner's choice.

## Tests
New rows in `test_keys`, `test_linkkeys_glue`, `test_kbdask`, `test_linkburst_glue`, `test_keyer_glue`, `test_send_glue`, `test_acall_glue`, `test_cwtext_glue`, `test_hell_glue`, `test_olivia_glue` and `test_tuneoff` (`sweeplink.h`). The A-CALL, beacon and sweep rows each have a KEY's run and a hand's, and the end of its own port and of the other.

29 parts of the change were undone one at a time in a throwaway copy: a test failed each time. The first F4 row had missed its part; it now tests the gap of the loop, where that part matters.

`armsyn.sh` since 4769d5bcc: 62 files, 0 errors, on the code as committed in a377308dd. The full host suite and panelsim were not run. The counts per test are in the hand-back.

`tools/devpeek-secrets.txt` needs no line: no new static variable is in a file it lists. The two new stand-ins for the drawn A-CALL and sweep screens are in `tools/panelsim/main/scene.c`, beside `Pmr171Oproto_KeyTunes`, not in `stubs.c`.

## The review's own rows
Not read: at the last look `run.log` had no `ALLDONE`. Its last line was "asis build exit 2".

## Seen, not changed
- PTT off alone doesn't end FT8 or JS8; their own stop message does. The owner's choice (review, question 5).
- PTT off from any client also ends a KEYER loop or WSPR beacon started by hand, but not a CW beacon started by hand.
- CAT's PTT off ends a WSPR beacon but not a KEYER clip.

## On the radio, later
Under the TX rules of the day.
1. Start FT8 CQ with the app's front-panel keys and kill the connector while it sends: RX within about 5 s, no further call. The same with a JS8 message.
2. The same with an A-CALL text at COUNT 3, killed on the air and again between two calls.
3. The same with the CW beacon.
4. Start each by hand at the radio and kill the connector: it goes on.
5. Press an A-CALL key in the app and Stop at once: nothing keys.
6. Once the radio can send a clip: a KEYER loop, Stop on the air and in the gap, then a kill in each.

## Next
The second transmit reader, then a firmware build and the merge check.
