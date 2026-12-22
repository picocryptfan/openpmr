# manual-3: manual claims taken from commit subjects, and chapter 4's rows

20 Dec 2026, branch `manual-1` (pull request #65). Brief `~/.local/state/openpmr/briefs/manual-3.md`. Docs only: no build, no radio. Code read on `origin/master` (the branch had no commits behind it). Merge commits: #178 `f0a83f9e`, #162 `a972d84a`, #172 `7c1348d5`, #173 `7e8086ee`, #187 `04dc0b57`, #191 `942ad43f`, #195 `df88dcdc`, #154 `d8e6da2c`, #157 `bde40972`, #134 `dcd3960c`.

Commits (each checked with `git show --stat`): chapter 5 `43a88a9e`, chapter 6 `cd44596b`, chapter 7 `a7208a26`, chapter 8 `22ea1318` (their messages are all the same one line, naming the PRs), chapter 4 `691c58a2`.

## 1. The ten claims

- #178 (ch 6): fixed. `ui_driver.c` `UiDriver_ShowTxErrorMessages` (PMR171 branch, about line 3144): the text held by `HAL_Delay(3000)` (1000 in the menu) now goes to the message line. The only text shown there on this board is "PA TX Power Factor is 0" (`no_bias` is false on the PMR-171). The manual now says that, and that the wait had held the trips, the TX timer and PTT's release.
- #162 (ch 5): fixed. `pmr171_cat_glue.c` `cat_link_gone`: a CAT key-up (ours or the FT-817 driver's) ends when the link it came on goes: USB unplugged or suspended, the open protocol's link dropping, the Bluetooth module's DISCONNECT. A key-up from another link stays. The serial port has no line state, so it doesn't end there. The manual said only "USB" and "keeps the link".
- #172 (ch 8): fixed. `web/link.js` lines 264-276: `setSignals` with RTS low is called twice, because on Windows one call left RTS high. The manual's "so opening the port can't key the radio" is cut (the code comment says a stock radio with PTT by RTS on would key in that gap). "Only PTT frames key it" kept (the code comment, line 265).
- #173 (the `pmr171` command-line tool): no sentence in the manual describes it. Nothing to fix.
- #187 (ch 7): fixed. `afsk.h`: two tone detectors, three slicers (level, lower tone +3 dB, -3 dB), duplicate frames dropped (`hdlc_multi`); `decrx.c` uses it for APRS. "Measured on a computer only": the benchmark is `firmware/test/bench_afsk.c`, host only.
- #191 (ch 5): kept, with detail. `pmr171_txcarrier_glue.c` `Pmr171TxCarrier_TuneKeyUp`: every tune (carrier, SWR sweep, tuner) is refused on FM from 28 MHz, reason "TX off: FM >28 MHz not known" (`txrefuse.c` line 53). "Built" is cut: `docs/reports/tune-fm28.md` says the firmware builds were owed.
- #195 (channel tone order, TX tone before RX tone): the manual never mentions it. Nothing to fix.
- #154 and #157 (ch 6): fixed. A-CALL ends on every trip, a refused key-up and the TX timer (`pmr171_acall_glue.c`); a trip is pushed to the open-protocol links as PTT off with its reason (`pmr171_txrefuse_glue.c` `Pmr171TxRefuse_Trip`), even inside the quiet time. "Built" cut.
- #134 (ch 6): fixed. `txprotect.c`: the pass needs an unknown reading, V/UHF, the V/UHF factor still unmeasured, the lowest step, the SWR trip on, the TX timer at 40 to 60 s, not a tune or sweep, and lasts 5 s (`TXPR_WATT_PASS_MS`); the screen text is "WATT READING NOT KNOWN / V/UHF: LOWEST STEP ONLY". On HF an unknown reading still counts as over. The manual had only "passes for 5 s at the lowest step".

## 2. Chapter 4's rows

`firmware/settings/settings.c` `st_table` parses to 278 rows (my script, `~/.local/state/openpmr/manual-3/dump.py`, which also reads each row's store default from `ui_configuration.c`); manual-2's 241 is not the table's count (the 14 it missed start with `ST_KEY_NONE + n` instead of a number). Fixed in the tables:

- Tuning step: 8 steps, not 7 (1 Hz, 10, 50, 100 Hz, 1, 10, 100 kHz, 1 MHz); default 100 Hz.
- Key light default is on (`lights.h` line 16: "on (the stock's is off)"); the manual said off. `docs/settings-app.md` line 17 also says off: it is behind the code.
- VOX level default is 10 (`vox.h` line 25); the manual said 1.
- Auto tune at SWR: 1.5 to 8.0 (the choices run off, 1.5 to 8.0), not 1.4.
- "mic or line" is the TX audio from row: mic, line in left, line in right, USB audio, USB I/Q.
- Tune power is steps 25 to 1 or "as TX power", not "keep current".
- "Factory" replaced by the store's value, and "UHSDR's" by the range, for: scope and waterfall rows, key beep and pitch, line out, Bluetooth, mic and line gain, mic type, AGC, NB, NR, notch, SAM, CW keyer rows, CW decoder (on by default), LSB/USB auto, digital decoding, Olivia centre, GPS, APRS, RS-232 CAT, USB to the PC, Broadcast FM defaults.
- Rows compared and unchanged: Brightness, Screen sleep, Meter, Key labels, Linked view, layout, Apps shown, TX carrier colour, TX lock, TX range, Region, SWR trip (default 3 on the PMR-171 branch), Watt protection, PA temp limit, Power meter scale, TX timer, handset volume, RX bass, treble, EQ, TX bass, treble, EQ, compressor, scan rows, clock rows, A-CALL rows, crypt and hop ranges.

## 3. The 11 "not known" items

- 7: settled (section 1). 5: partly (section 2); the rest is below.
- 8: #97 ("CW-R and CW-L are CW from every path") is still open, so the manual's "CW-L and CW-R of CAT are taken as CW" may hold on some paths only. Not read.
- 9: FT2: `docs/coverage.md` line 31 lists it as "to check"; it stays out of the manual.
- 1, 2, 3, 4, 6, 10, 11: not settled: they need a radio, a release header after test.12, or a read of the CHANGELOG and the install steps I did not do in this job's calls.

## Still not known (rows left as they were)

- Hidden-settings conflict, not settled: `settings.c` has rows for CAT in sandbox, CAT IQ frequency, CW threshold and CW 3 Goertzel, and `hidden-settings.md` and the manual's hidden table say they are hidden. Whether another place hides them (the glue, an `#if`) is not known; read `st_shown` callers and `pmr171_uiapps_glue.c`.
- Defaults not settled: Volume limit (two `CFG_MAX_VOLUME_DEFAULT` definitions in `ui_configuration.c` lines 44 and 48; the manual's 16 is unchecked), AGC threshold (5 or 20), S-meter attack and decay, Knobs follow TX, SSB and AM TX filter, TX mutes line out, the on-Mode switches (`AM_MODE_DISABLE=1`), CW noise cut and the other CW decoder flags, CW offset, FM deviation, FreeDV mode, Olivia pair, Dynamic tuning, Smooth tuning, Keep out-of-band, the tuner time limit and readings rows (the manual's line is cut in my read).
- The Power table rows (band, point, step, watts) are in `settings.c` and I did not find them in the manual.
- `docs/settings-app.md` is behind the code on Key light.

## Next

Settle the hidden-settings conflict and the defaults above (`st_shown` and the glue's row text, then `ui_configuration.c`), then the Power table rows. Dump file: `~/.local/state/openpmr/manual-3/dump.txt`.
