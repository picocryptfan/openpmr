# app-hand: a tap in the app is the user's hand (28 Dec 2026)

Branch `app-hand`, cut from `sb-pick` (#475, 6715ffa98); the pull request comes after #475. No radio, no probe.

## 1. The app's PTT on in the pass another holder lets go
- Cause: with the release asked for and not yet taken, `ts.txrx_mode` is still TX, so `opctl.c`'s `ptt()` answered "another source" and the release then ended TX.
- Mend: one condition in `radio()` (`pmr171_oproto_glue.c`). TX that is up only for a plain release (`RadioManagement_LettingGo`) isn't another source, as a carrier already isn't. The PTT is then asked every check (TX lock, TX range, protection) and holds the over from there, as CAT's PTT does. A stop isn't a plain release, so a PTT on after a stop is refused as before. Since the review (80b08171d) it is taken only while nobody else holds TX or has asked since the release (section 3). The TX timer runs on: it is one over.
- Tests (`test_pttend`, `one_pass`): six holders whose release is a message, by the app on USB and on Bluetooth, in two modes. Before the mend 48 of the new checks failed, all of them the over not held. The rest already passed and still do: TX ends in the handler's next pass when the app lets go, its link goes or lapses in the same pass or later, control is taken back, TX lock refuses, a stop comes first, or the app's press comes before the other release (refused, as before).
- A bare stop request while the app holds the PTT doesn't end the over; it doesn't for any holder today ("ESC while the PTT is held" in the same test).

## 2. The side, the mode, the band and the dial from the app (524a4c807)
- Cause: the app's taps and a program's sets came to the radio as the same message (STATE_SET), so the radio held a side tapped in the app as it holds WSJT-X's.
- Why a field and not the Mode row: the row covers a tap on LSB or USB, but a typed frequency after a program's side, and the dial, have no message of their own. Picking LSB on the row while the radio is already on LSB also leaves the decoder.
- STATE_SET has a new last field, mask bit 6, `by`: 0 a program (as left out), 1 a key or a typed frequency, 2 the dial. Bit 8 of the second capability word says the radio takes it. Both numbers are free on every branch on GitHub; they are written in the shared number list.
- In the radio, `by` 1 turns off the two "a program is at it" marks of `sb-pick` for that message; `by` 2 tunes by the knob's own function.
- In the app: LSB/USB, the `m` key, a typed frequency, spots and tune links, the FT8, JS8 and WSPR band lists and the WEFAX stations send 1; the dial's digits, wheel and arrows, the up and down buttons and a click in the spectrum send 2, or 1 when they land in another ham band (0ae785476). The app no longer sends USB after a mode is picked, nor with a band picked while FT8, JS8 or WSPR is on: that wiped a user's LSB pick. The rigctld servers (`web/rigctl.js`, `app/src/rigctld.rs`) send no `by`.

| | Older app | New app |
|---|---|---|
| Older radio | as today | as today: the link leaves `by` out, and USB is still sent for FT8 and the like |
| New radio | as today: its taps count as a program's | as the radio's own keys and knob |

- The app's dial across bands (decided 28 Dec, 0ae785476): a move into a ham band other than the one the radio is in is sent as a typed frequency, so it takes that band's side and memory, as before this branch. A digit dragged from 7 to 14 MHz picks USB. The app looks at the bands as each message goes out, so a band passed while the last message was on its way counts for nothing.
- Out of every ham band the dial is the knob: the mode, the side and the band memory in use stay. The way back in is sent as typed: into the same band nothing changes, into another it takes that band's side. The air band is out of the ham bands, so a dial move into it no longer picks AM; typing a frequency there does.
- A slow drag still leaves its last frequency in the memory of each band it stopped in, as before this branch.
- The demo radio has no `by`: it acts as an older radio.

## 3. Tests
- `test_modeset_glue`: the same taps on the radio's keys and in the app, every mode with a kept side, 5 dials, 15,750 runs: the side and the kept pick are the same in all. With `by` 0, which is what every tap was before, LSB on 80 m still stays on 20 m (checked beside it, SSTV and RTTY), and voice goes to the new band's side either way.
- `test_setstate_glue` (which function each `by` calls, in the order set), `test_oproto`, `test_helloack_glue`, the shared vectors (1 good, 3 bad).
- `web/test/app-hand.test.js`: 6 tests, all 6 fail on the app before this.
- Old checks changed because bit 6 is now known: the "unknown mask bit" in `test_oproto.c`, `test_oproto.py` and `oproto.test.js` is now bit 7; the vector counts; `test_helloack_glue`'s capability word.
- Counts on 524a4c807: test_modeset_glue, _modekey_glue, _setstate_glue, _oproto, _catfreq_glue, _chanui_keyed, _vfoctl_glue, _cwkeep, _pttrefuse, _stopkeys, _pttover 0 failed; test_helloack_glue 96 and test_pttend 5151 checks, 0 failed; `test_oproto.py` 29 passed; the app's whole folder 969 of 969.
- The review (80b08171d to 82dbe394e): the app's PTT was taken beside a holder that remained, or a press made since the release; the over is now free only with no other holder and no newer request. `test_pttend` has the 8 holders in every pair, both orders, and the app's press beside each: 9735 checks, 0 failed; 180 of them fail on ac9160b38's condition (counted again on 2890ba479; the 144 here before was counted without the last two rows, the paddle's tap and the link's end). 19 broken copies: the branch's tests caught 9, with the new rows 18; the one left (an old stop kept past a newer press) still ends TX.
- Counts on 0ae785476: test_vfoctl_glue, _setstate_glue, _helloack_glue, _modeset_glue, _oproto 0 failed; the app's whole folder on 36bf6e3b4 976 of 976. test_pttover, 1939 checks, 0 failed, ran on 80b08171d's text just before its commit. ARM syntax check on 82dbe394e: armsyn: 1 files, 0 with errors, 82dbe394e.
- Not run: the full host suite, the firmware build (queued), the app's Rust tests (no Rust file changed), anything on a radio.

## 4. Radio rows for the coordinator
1. App, SSTV on 3.845 MHz: USB, then LSB, then type 14.230: USB. 2. The same by Hamlib: LSB stays. 3. App, FT8 on 20 m, LSB, then 40 m in the FT8 page's band list: LSB. 4. Hold to transmit in the app as a CAT program unkeys (needs the TX rules).

## Next
- After the review of #475 (5eca2f860): a frequency typed in the app that takes the radio off a channel counts as a hand to the end of the message (`Hand` now closes after `RemoteApply`). Every route is listed in `sideband-auto.md` section 7.
- Merge after #475; the firmware build's result; the rows above.
