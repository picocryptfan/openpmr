# wspr-host-2: WSPR type 2 and 3 messages, drift search, second pass

Agent: pmr171-dev, Opus high (code that will run on the radio and later key it). Call budget 32, hard: about 4 for reading, 20 for the code and tests, 3 for the checks, the last 5 for the report. Items in priority order; stop an item that grows past 8 calls and put it in Next. Written 2 Dec 2026 17:28 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/wspr-host-2`, branch `wspr-host-2` (main only; the fork is not touched). Read `docs/reports/wspr-host.md` in full (25 lines) and search `firmware/wspr/` for what each item changes; don't read whole files you don't change.

## Why

`docs/coverage.md`, weak signal: "WSPR beacon and decode". wspr-host left type 1 only, single pass, no drift: compound calls and 6-character grids can't be sent or read, and signals at -30 to -31 dB in 2500 Hz are missed.

## What to do

1. **Type 2 and 3 messages**, encode and decode: compound calls (prefix or suffix, as WSJT-X does) with power, and the hashed call with a 6-character grid; the 15-bit call hash table kept small (a fixed number of entries, stated), filled from decoded type 1 and 2 messages and used to name type 3 senders (unknown hash shown as `<...>`). The beacon's choice of message types for a compound call or a 6-character grid (the type 2 / type 3 pair, alternating slots). Host tests against reference vectors you can make here, and refused inputs.
2. **Drift search**: drift of -4 to +4 Hz across the slot in the coarse search, the fine sync and the symbol demodulation. Decode test with drifting signals.
3. **Second pass**: subtract each decoded signal from the window and search again. Decode test: the SNR at 50% decoded before and after, and the time per slot on the host.
4. Arena bytes after these (`wspr_rx_bytes()`), still inside the 256 KiB arena with the check against the high-water.

## Leave alone

The fork (`uhsdr/`), the screens, the keys, `tools/panelsim/`, `firmware/txpolicy/`, the TX path and PTT, the store. No device, no USB serial port. Commit nothing from `vendor/` or `swd/`; no code copied from another project unless its licence lets it into a GPLv3 fork (name it and its licence in the report). Scratch files under `$CLAUDE_JOB_DIR/tmp/wh2-*`.

## Checks

Host tests by name (`test_wspr` and anything you touch), run any time. `make -s -C firmware check test` once at the end, after `flock -w 590 ~/Work/pmr171-open-source/build/merge-check.lock true` in the same command; if that wait times out, don't wait again: commit, push and hand back with it listed as not run. No ARM build (the coordinator's merge check does it). Run each in the foreground with a `timeout` above its length. Commit and push after each item.

## Report

`docs/reports/wspr-host-2.md`, at most 25 lines: each item with commits and tests (by name, with counts), the hash table's size, arena bytes, the decode table with the SNR at 50% decoded (single pass and with the second pass), drift results, the time per slot, Next (the fork glue, the screen, the beacon's TX through the TX check, the web app, an M7 timing). Branch pushed. Hand back at most 5 lines.
