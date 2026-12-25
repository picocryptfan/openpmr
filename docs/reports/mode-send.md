# mode-send: each mode sent over the USB link (25 Dec 2026)

`tools/usbctl/mode_send.py` sends one mode a call, watches it, writes the record and puts the radio back. **The second TX review (25 Dec) allows it into a load with a person at the radio, one mode a call, who changes no setting while it runs. On an antenna with nobody there it waits for a look at the third review's mends below, and then for the timed runs.** It has only been run against radios made of Python (`test_mode_send.py`, `test_mode_guard.py`): nothing here was measured on a radio.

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

With `--air` a short send comes first, always: the same message, cut after 2.5 s (3 s at most, so it ends before the call sign), at the lowest of steps 10 to 14 that reads an SWR on that band. That goes by the least watts in the rota's key-ups (`rota/tx-results.tsv` in the state folder), or at a step they don't have by `steplimit.py`'s table: 11 on 40, 20 and 17 m, 1.1 to 1.8 W on the owner's meter (17 m by the table only). It is never over 3 W there. **On 80 m the first of those steps is 7.1 W, and 30 and 15 m were never measured, so `--air` refuses all three.** The step asked for follows 30 s later, only when the first read an SWR under 3; each send must read one within 1 s of its key-up. The highest step is the last one at 5 W or less: 14 on 40 m, 13 on 20 m, 12 on 17 m. On 25 Dec step 11 read 3.07 to 3.79 on 40 m and 3.60 to 14 on 20 m, so both would stop there until the tuner is matched.

## What stops a send
- PA 50 C, supply under 11.5 V, SWR over 3, either of the first two not known, or more forward power than the step makes (`tools/swd/steplimit.py`).
- Nothing read for 0.5 s, a trip, an ERROR, the USB lost, a key-up it didn't ask for, or the mode's longest send passed.
- Anything the link shows of a person at the radio: frequency, mode, step, split, a setting, PTT or a key ending the send, control taken back. The SWR trip, TX timer, Low power, the other protections, the mode, TX lock and the step are read again after the last file is written, right before each key-up.

It then sends PTT off and every mode's stop until the radio reads receive twice running, for up to 75 s, opening the port again if it has to. TX lock goes on and is read back. After a USB loss, a missed read or a touch, nothing else is put back: the values found are in the record. Each of these ends the run for good, at every stage (485278b2f), and leaves the stop file.
- Before a key-up, in the gap too: no key-up, TX lock on, the settings back. In a send: the stops, TX lock, the settings back.
- In the unkey or TX lock, between the two sends or after the last: those go on to their end undisturbed, then the run stops. The radio's record is read again after TX lock, so a trip or a limit after the last look stops it too. Between the sends every stop is then sent once more.
- While the settings go back: they go back whole, then exit 2. A second signal changes nothing: the first already ends the run, and none can cut the stops short. A signal later than that, while the record is written, changes neither the exit code nor the radio.
- The backstops: The radio's TX timer is set to 60 s for the run, and the 30 s gap uses `usbctl.py`'s own record of the last key-up.

## Kept apart from usbctl.py
`usbctl.py` is not changed, and refuses these frames as before, with `--tx` too (tested). `mode_send.py` has its own link class. Every frame goes through `send_guard()`: a frame that keys passes only if `last_look()` let out those exact bytes, and once; PTT on passes until the unkey. The rest is stops, a few set-up frames, and `usbctl.py`'s own list with its TX off.

## The watchdog
`mode_guard.py` runs as a systemd unit of its own, and no send starts until it is seen running. The script gives it a sign of life each time it has looked at every limit. When none comes for 1.5 s, a phase runs over its longest time, the script is gone in the middle of a send, or the script couldn't confirm its own unkey, the guard ends the script, opens the port, sends every stop until the radio reads receive twice running, and puts TX lock on and reads it back. Only then come the files; if the first try fails, the files and the radio's lock go beside the next ones, never before one. It tries 50 times over at least 6 minutes. The script writes no file from just before a key-up to after TX lock is back on: the frames log waits in memory, and a kill in the middle of a send loses that send's part. Nothing else is put back. A guard that goes away stops the send.

## The third review's findings
The first review's are in this file at 578049306, the second's at 99c7e6f67, all mended. One mark before the key-up starts the gap, good for the longest send, the TX timer after it and 30 s: after a cut-off CW send the next run waits 131 s.

| Finding | Mend |
|---|---|
| S1 a signal, a lost USB or a trip in the unkey after the first send did not stop the second | Every signal is kept, asked for before each frame that keys and on each pass over the limits; what the unkey or TX lock went on past stops the run; the record is read again. The same after the last send, which said SENT |
| S2 `steplimit.py` loaded in the first keyed pass | Loaded in the set-up; a test sees no file opened while keyed |
| T1 to T3, the timed runs | Below |

Every place that catches everything, and what a signal does there:
- `mode_send.py`: `unkey()`, `lock_on()`, `put_back()` and `close()` go on; the signal is kept and their caller stops the run. `go()` takes it as the end; after that none raises. `write_whole()` and the watchdog's start clean up and raise it again. The log's and `open()`'s catches let it through. `mode_guard.py` ignores signals on purpose: its work is the unkey.
- `timed.py` had the same fault: a Ctrl-C in its first look's close, in its stops, TX lock or putting back was lost, and one as the script started left that script running. Mended the same way.
- `usbctl.py`: no fault of this kind found, by reading, and it is not changed. Its catches either raise again or unkey on every path and raise a Stop; the rest catch `Exception`, which a signal is not. A first signal inside `unkey_all()` cuts that one short, and `main()` then runs it whole. `x_keyup()` reads the record after its unkey.

Tests: on 1ee67fb73, in the sandbox with no USB: `test_mode_send.py` 199 passed, `test_mode_guard.py` 24; the runner's own `test_timed.py` 16, with real processes and a made-up radio. On the code before (99c7e6f67) 30 of the 34 new cases of `test_mode_send.py` failed; the other 4 are limits it stopped at already. Of the runner's three rows, its gaps between words and its signals, on the runner before: 4 failed 2 passed. The sweep puts a signal at every frame near each key-up, every second one through the unkey between the sends and the gap's start, and every one at the end, and a second one 7 frames on: no run keyed again after it. Nothing here was measured on a radio. Open, not in this job: N4 (the guard ends the script after about 1.5 s of USB loss, so no record), N6 (a kill during the set-up leaves the settings and says nothing), N7 (the laptop's lid), N8 (`usbctl.py` doesn't look for the stop file).

## The timed runs
`~/.local/state/openpmr/mode-send/timed.sh` (not in the repository) keys 40 m at step 1, 7165 kHz, and cuts each send off 2 s in: a, the script killed; b, stopped; c, the watchdog killed and then the script. It times the radio's own state over a new link, and runs `mode_send.py` with `--bench`, since `--air` refuses a step that reads no SWR. Not run on a radio yet.
- T1: it sends `--text`, "VVV VVV VVV VVV" by default, 9.6 s of CW at 20 words a minute, with no call sign unless `--station` is given. The keyer's speed is read first: a text under 5 s keys nothing. T2: in c and d TX lock goes on after 3 s of receive with no new key-up. A send that lasts as long as its text is said to be uncut.
- T3: a, b and c don't test the 5 s rule: in a and b the watchdog acts after about 1.5 s, and in c the runner opens the port at once, which ends the link by itself. So c shows how soon the radio is safe, not what the port's close alone does. Row d, new and only by name (`timed.sh d`), tests the rule. It keeps a second handle on the script's port, so DTR stays up, kills the watchdog and the script, and sends nothing. The radio's pushes should stop 5 s later; their SWR, PA and supply are looked at meanwhile. After 3 s with none, unwatched, it opens a link. It sends PSK31, one key-up from start to end, so the radio's record tells the rule (about 7 s) from the runner's own HELLO (about 10 s). If the rule fails the stops go out within 6.5 s; if the runner dies the port closes.

## What a script can't mend
- The computer itself stopping, or the script and the guard killed together: then only the port's close, the message's own end, the radio's rule that ends a link silent for 5 s (`firmware/rtsrule/rtsrule.h`; read, not measured) or its 60 s TX timer ends the send, and TX lock stays off.
- A program of another user (a modem service, say) that had the port open before: it isn't seen, it keeps DTR up after a kill, and it can keep the guard's open from working.
- A radio that comes back from a USB loss under another port name: the guard tries only the first one.
- The last FT8 or JS8 text sent stays in the radio's memory until its next send or a restart, and goes to any program that connects. After a stop with somebody at the radio, a USB loss or a kill, the FT8 station stays there too; the last line says so.

## What it can't do yet
See a key or knob that changes nothing the link reports, such as the volume. Only the probe's counters show those. Put back the FT8 clock; TX lock is left on, even if it was off. Choose the JS8, PSK or RTTY speed, or the sideband: it sends with what the radio has. Run when a protection isn't at the firmware's default (or the value in R7's record): it refuses. WSPR, FreeDV, voice, Hellschreiber, 160, 60 and 12 m, or anything over 30 MHz.

Not known: how soon the radio receives after a kill (rows a to c), whether the 5 s rule ends a send (row d), and whether DTR's fall alone does (no row). For the next look, first: `on_signal()`, `unbroken()`, `after_unkey()`, `between()`, and row d's `take()` and `silent()`. Next: the look at these mends, the timed runs (d only if the look allows it), then the bench rows above in the order of `docs/reports/tx-modes.md`.
