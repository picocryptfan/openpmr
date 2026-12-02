# wspr-host: WSPR encode and decode, host-built and tested, for the mode arena

Agent: pmr171-dev, Opus high (code that will run on the radio and key it). Call budget 34, hard: about 5 for reading, 20 for the code and tests, 3 for the checks, the last 6 for the report. Items in priority order; stop an item that grows past 8 calls and put it in Next. Written 2 Dec 2026 11:29 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left in the report, stop.

## Start

Worktree `/home/user/Work/pmr171-wt/wspr-host`, branch `wspr-host` (main only; the fork is not touched in this job). Read `docs/roadmap.md` items 62 and 76, `docs/reports/ft8-host.md` (how FT8 sits in the mode arena, its slot engine and its decode test at a given SNR), and `firmware/arena/arena.h`, `firmware/ft8/fx.h` and `fx_clock.h` (search, don't read whole). Look at the `test_ft8` rule in `firmware/Makefile` as the pattern.

## Why

Roadmap 62: "WSPR beacon timed by GPS. WSPR decode in the mode arena (76), in 16-bit." WSPR is in the owner's list of what done means (`docs/coverage.md`, weak signal: "WSPR beacon and decode").

## What to do

1. **Encoder** in `firmware/wspr/`: callsign, 4-character grid and power in dBm to the 162 four-tone symbols (type 1 messages; compound calls in Next), plus the tone frequencies for a given audio offset. Host test against known symbol vectors (a published reference message, or one made by a reference encoder you can run here) and refused inputs (bad call, bad grid, power not in the WSPR list).
2. **Decoder**, 16-bit, its working area taken from the mode arena (`firmware/arena/`): a 2-minute slot of audio decimated as it arrives, then a search across the 200 Hz band, and the Fano (or another proven) decoder. Use an existing open decoder whose licence lets it into the GPLv3 fork (WSJT-X's wsprd is GPLv3; name what you use and its licence in the report), or write one. State the arena bytes it needs: it must fit beside nothing else, within the arena's size.
3. **Decode test** like FT8's: synthesized WSPR signals with noise, the share decoded at several SNRs (in 2500 Hz), several signals in one slot, and the time per slot on the host. Report the SNR at 50% decoded.
4. **Slot timing:** start on even UTC minutes plus one second, from `fx_clock` (GPS or set time), for both receive and the beacon; the beacon's every-N-slots choice and its share of slots as settings (values only, no menu rows yet). No TX glue: the beacon's keying goes through the TX check in a later job.

## Leave alone

The fork (`uhsdr/`), the screens, the keys, `tools/panelsim/`, `firmware/txpolicy/`, the TX path and PTT, the store. No device, no USB serial port. Commit nothing from `vendor/` or `swd/`; any third-party source goes under `firmware/third_party/` with its licence file. Scratch files under `$CLAUDE_JOB_DIR/tmp/wh-*`.

## Checks

Host tests by name (`test_wspr` and anything you touch), run any time. `make -s -C firmware check test` once at the end, after `flock -w 590 ~/Work/pmr171-open-source/build/merge-check.lock true` in the same command; if that wait times out, don't wait again: commit, push and hand back with it listed as not run. No ARM build (the coordinator's merge check does it). Run each in the foreground with a `timeout` under 590 s per call; never hand back with one still running. Write each checks line only from a finished log.

## Report

`docs/reports/wspr-host.md`, at most 25 lines: each item with commits and tests (by name, with counts), the decoder's source and licence, arena bytes, the SNR at 50% decoded, the time per slot, Next (the fork glue, the screen, the beacon's TX through the TX check, the web app). Branch pushed. Hand back at most 5 lines.
