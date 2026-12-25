# mode-send: each mode sent over the USB link (25 Dec 2026)

`tools/usbctl/mode_send.py` sends one mode a call, watches it, writes the record and puts the radio back. **It has not had its TX review, and nobody keys with it before that.** It has only been run against a radio made of Python (`tools/usbctl/test_mode_send.py`): nothing here was measured on a radio.

## At a bench
1. A 50 ohm load on the HF port. The image needs 4d1f333b2 (test.13 and test.14 send the digital modes about 96 dB too weak).
2. A station file outside the repository, with a `CALL=` line and a `GRID=` line. FT8, FT4, JS8 and packet are refused without it. The script never prints it or writes it to a record.
3. A dry run, which opens no port: `python3 -I tools/usbctl/mode_send.py ft8 --hz 14074000 --step 10 --station FILE`
4. The send: the same with `--run DIR --key --bench`, and `--record DEVICE` for a receiver's sound (`arecord -L` lists them).
5. Read the last line and `DIR/MODE-STAMP.json`: UTC, watts, SWR, PA temperature, supply, seconds keyed, why it ended, and what did not go back.

Exit 0 is sent and put back, 1 sent with something off, 2 stopped, 3 refused. After a stop, no keyed run starts until a person has looked and deleted the file the message names.

## One row a mode
A pass is exit 0 with watts read, and the text, message or picture read by the program. The programs' commands come from what I know of them; none was run here.

| Mode | Sends | Longest key-up, with margin | Read by |
|---|---|---|---|
| `cw` | `--text`, by the keyer at its own speed | 32 s, the whole send | fldigi, CW |
| `rtty` | `--text` | 32 s | fldigi, RTTY |
| `psk31` | `--text`, at the radio's PSK speed | 32 s | fldigi, BPSK31 |
| `olivia` | `--text`, at the radio's pair | 47 s | fldigi, Olivia, the same pair |
| `ft8` | one CQ, once, in the next slot | 14.1 s | `jt9 -8 FILE.wav` (WSJT-X) |
| `ft4` | the same | 6.5 s | `jt9 -5 FILE.wav` |
| `js8` | one CQ, up to 3 frames, at the radio's JS8 speed | 26.8 s a frame | JS8Call, live |
| `sstv` | Robot 36, colour bars and a grey ramp | 39.4 s | QSSTV |
| `packet` | one packet on FM, 10 m only | 4.5 s | `atest FILE.wav` (Dire Wolf) |

Bands: 80, 40, 30, 20, 17, 15 and 10 m, and 10 m with `--bench` only. The dial and 3 kHz each side (CW 1 kHz, packet 8 kHz) must be inside the band. Steps 1 to 25. On an antenna (`--air`) every mode needs the station file, and `sstv` is refused: its picture carries no call sign.

## What stops a send
- PA 50 C, supply under 11.5 V, SWR over 3, either of the first two not known, or more forward power than the step makes (`tools/swd/steplimit.py`).
- Nothing read for 0.5 s, a trip, an ERROR, the USB lost, a key-up it didn't ask for, or the mode's longest send passed.
- Anything the link shows of a person at the radio: frequency, mode, step, split, a setting, PTT or a key ending the send, control taken back.

It then sends PTT off and every mode's stop until the radio reads receive twice running, for up to 75 s, opening the port again if it has to. TX lock goes on and is read back. After a USB loss, a missed read or a touch, nothing else is put back: the values found are in the record. The radio's TX timer is set to 60 s for the run, and the 30 s gap uses `usbctl.py`'s own record of the last key-up.

## Kept apart from usbctl.py
`usbctl.py` is not changed, and refuses these frames as before, with `--tx` too (tested). `mode_send.py` has its own link class. Every frame goes through `send_guard()`: a frame that keys passes only if `may_key()` let out those exact bytes, and once; PTT on passes until the unkey. The rest is stops, a few set-up frames, and `usbctl.py`'s own list with its TX off.

## What it can't do yet
- See a key or knob that changes nothing the link reports, such as the volume. Only the probe's counters show those.
- Put back the station set in the radio: the link has no read for it, so the radio keeps the file's. The FT8 clock stays set too. TX lock is left on, even if it was off.
- Know Olivia's length beforehand: a slow pair is cut at 47 s.
- Choose the JS8, PSK or RTTY speed, or the sideband: it sends with what the radio has.
- Run when a protection isn't at the firmware's default (or the value in R7's record): it refuses.
- WSPR, FreeDV, voice, Hellschreiber, 160, 60 and 12 m, or anything over 30 MHz.

## For the TX review, first
1. `Sender.go()` and `unkey()`: every way out ends in an unkey that was read back.
2. `send_guard()` and `may_key()`: nothing else can key.
3. `check()` and `take()`: each limit, and the 0.5 s.
4. CW, text, FT8, JS8 and Olivia sends have no keep-alive in the radio. If this program hangs with the port open, only the message's own end or the 60 s TX timer unkeys. If it dies, the port closes and the radio ends the send.

Next: the TX review, then the bench rows above in the order of `docs/reports/tx-modes.md`.
