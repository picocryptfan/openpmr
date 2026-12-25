# mode-send: each mode sent over the USB link (25 Dec 2026)

`tools/usbctl/mode_send.py` sends one mode a call, watches it, writes the record and puts the radio back. **Its first TX review's findings are mended (4c4021a5e) and wait for a second look; nobody keys with it before that.** It has only been run against radios made of Python (`test_mode_send.py`, `test_mode_guard.py`): nothing here was measured on a radio.

## At a bench
1. A 50 ohm load on the HF port. The image needs 4d1f333b2 (test.13 and test.14 send the digital modes about 96 dB too weak).
2. A station file outside the repository, with a `CALL=` line and a `GRID=` line. FT8, FT4, JS8 and packet are refused without it. The script never prints it or writes it to a record.
3. A dry run, which opens no port: `python3 -I tools/usbctl/mode_send.py ft8 --hz 14074000 --step 10 --station FILE`
4. The send: the same with `--run DIR --key --bench`, and `--record DEVICE` for a receiver's sound (`arecord -L` lists them). `DIR` can't be in a git work tree: the sound holds the call sign as sent.
5. Read the last line and `DIR/MODE-STAMP.json`: UTC, watts, SWR, PA temperature, supply, seconds keyed, why it ended, and what did not go back.

Exit 0 is sent and put back, 1 sent with something off, 2 stopped, 3 refused. The stop file is written before the first key-up and goes only at a clean end, so a stop, a kill or a full disk leaves it: no keyed run starts until a person has looked and deleted it. Nor does one start while `usbctl.py` has a radio not put back.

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

With `--air` the same message goes out first at a low step (at most 1 W on the owner's meter: 6 on 80 m, 10 on 40, 20 and 17 m), then, 30 s later, at the step asked for. The first must read an SWR under 3, and each send must read one within 1 s of its key-up, or it stops. The highest step is the last one at 5 W or less there: 9 on 80 m, 14 on 40 m, 13 on 20 m, 12 on 17 m. 30 and 15 m aren't measured and take the lowest of these, 6 and 9.

## What stops a send
- PA 50 C, supply under 11.5 V, SWR over 3, either of the first two not known, or more forward power than the step makes (`tools/swd/steplimit.py`).
- Nothing read for 0.5 s, a trip, an ERROR, the USB lost, a key-up it didn't ask for, or the mode's longest send passed.
- Anything the link shows of a person at the radio: frequency, mode, step, split, a setting, PTT or a key ending the send, control taken back.

It then sends PTT off and every mode's stop until the radio reads receive twice running, for up to 75 s, opening the port again if it has to. TX lock goes on and is read back. After a USB loss, a missed read or a touch, nothing else is put back: the values found are in the record. The radio's TX timer is set to 60 s for the run, and the 30 s gap uses `usbctl.py`'s own record of the last key-up.

## Kept apart from usbctl.py
`usbctl.py` is not changed, and refuses these frames as before, with `--tx` too (tested). `mode_send.py` has its own link class. Every frame goes through `send_guard()`: a frame that keys passes only if `may_key()` let out those exact bytes, and once; PTT on passes until the unkey. The rest is stops, a few set-up frames, and `usbctl.py`'s own list with its TX off.

## The watchdog
`mode_guard.py` runs as a systemd unit of its own, and no send starts until it is seen running. The script gives it a sign of life each time it has looked at every limit. When none comes for 1.5 s, a phase runs over its longest time, the script is gone in the middle of a send, or the script couldn't confirm its own unkey, the guard ends the script, opens the port, sends every stop until the radio reads receive twice running, puts TX lock on and reads it back, and writes the stop file. It tries 46 times over at least 6 minutes. Nothing else is put back. A guard that goes away stops the send.

## The first review's findings
Each test below fails with its mend taken out (23 mends taken out, 23 caught).

| Finding | Mend |
|---|---|
| H1 signals | One signal raises, once in a run; the rest do nothing. Unkey, TX lock, record, stop file, in that order, each whatever the one before did |
| H2 DTR | HUPCL on at each open and read back, DTR up, the port closed to other programs; HUPCL back only after a confirmed unkey and TX lock. Refused when another program of this user has the port open |
| H3 stop file | Written before the key-up; looked for again once the radio's lock is held |
| H4, H5 | The watchdog, and the `--air` steps above. Under 0.08 W forward the radio shows an SWR of 1.0 or an old one (`meters.h`), so that doesn't count as read |
| M1 log | The frame goes to the radio before the log, and a failed log never raises; it makes the run exit 2 |
| M2 mode | Read again after each dial move, before the key-up and at the put-back |
| M3 Olivia | Its time is worked out from the radio's pair, and over 45 s is refused |
| M4, M5 call sign | The FT8 station found in the radio goes back; `usbctl.py` and `rx-trial.py` keep the frames that can hold a call sign out of their logs; a `--text` with the call sign or grid is refused |
| L1 to L4 | TX lock not confirmed keeps the stop file; the gap is marked again at each key-up; the git folder; `usbctl.py`'s record |

The review's own runs again: 180 runs with a fault thrown in, 0 left keyed, unlocked or with no stop file (5 before); SIGTERM and SIGHUP together, 0 of 10 died (10 before); `timeout`, 6 of 6 unkeyed; the call sign in 0 of 27 runs' files. The script killed (`kill -9`), stopped (`kill -STOP`) and hung in each of 9 phases, 27 real processes: 27 ended receiving with TX lock on. Seven signals at once in 3 phases: 3 of 3. `test_mode_send.py` 127 passed, `test_mode_guard.py` 21, `test_usbctl.py`, `test_usbwatch.py` and `test_rx_truth.py` 939, on 4c4021a5e. The systemd unit was started once, with no port, and seen running after 0.22 s.

## What a script can't mend
- The computer itself stopping, or the script and the guard killed together: then only the port's close, the message's own end or the radio's 60 s TX timer ends the send.
- A program of another user (a modem service, say) that had the port open before: it isn't seen, it keeps DTR up after a kill, and it can keep the guard's open from working.
- A radio that comes back from a USB loss under another port name: the guard tries only the first one.
- The last FT8 or JS8 text sent stays in the radio's memory until its next send or a restart, and goes to any program that connects. After a stop with somebody at the radio, a USB loss or a kill, the FT8 station stays there too; the last line says so.

## What it can't do yet
- See a key or knob that changes nothing the link reports, such as the volume. Only the probe's counters show those.
- Put back the FT8 clock; TX lock is left on, even if it was off. Choose the JS8, PSK or RTTY speed, or the sideband: it sends with what the radio has.
- Run when a protection isn't at the firmware's default (or the value in R7's record): it refuses.
- WSPR, FreeDV, voice, Hellschreiber, 160, 60 and 12 m, or anything over 30 MHz.

## For the second look, first
1. `Sender.go()`, `keyed_run()` and `unkey()`: every way out ends in an unkey that was read back, then TX lock, the record, the stop file.
2. `mode_guard.py`: `why_act()`, `act()`, `attempt()`; and `alive()`, where a sign of life is given.
3. `between()` and `may_key()`: the low step first.

Not known, and only a bench run with a load settles it: whether DTR falls and how soon the send ends after a kill; whether the low steps give the 0.08 W an SWR needs. The radio's uncorrected watts were 0.05 to 0.07 W at step 10 on 40, 20 and 17 m (`steplimit.py`), so on an image with no meter scale those bands may stop at the first send. Next: the second look, then the bench rows above in the order of `docs/reports/tx-modes.md`.
