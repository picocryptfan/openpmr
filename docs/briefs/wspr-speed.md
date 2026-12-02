# wspr-speed: the WSPR decode's whole time cut, its fine search first

Agent: pmr171-dev, Opus high (decoder code that runs on the radio). Call budget 32, hard: about 4 for reading, 20 for the code and tests, 3 for the checks, the last 5 for the report. Items in priority order; stop an item that grows past 10 calls and put it in Next. Written 2 Dec 2026 21:33 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/wspr-speed`, branch `wspr-speed` (main only; the fork is not touched), from master 6cc75db (local merges not yet on origin's master; your branch push carries them). Read `docs/reports/wspr-glue-2.md` (25 lines) and search `firmware/wspr/` for `fine`, the candidate loop and `wspr_rx_step`'s slice kinds; don't read whole files you don't change.

## Why

`docs/coverage.md`, weak signal: "WSPR beacon and decode". The slices are short now (2.0 to 2.4 ms on the host), but the whole decode takes 291 to 325 ms on the host, about 6 to 6.5 s on the M7 by wspr-glue's factor of 20, against 6 s between the window's end and the next even minute. `fine()` is most of it: 1.2 ms a trial, 48 trials a candidate.

## What to do

1. **`fine()`:** cut its time without losing hits: tone tables built once per slot instead of per trial, a coarse-to-fine search over time and frequency instead of every trial, the coarse stage's estimate used to narrow the search, whatever the code shows is spent for nothing. Same hits (call, Hz, SNR within 1 dB, dt within 0.1 s) on every decode test, and the SNR at 50% decoded no worse than wspr-host-2's table by more than 0.5 dB.
2. **Then the next largest cost**, by the same rule, if the whole decode on the host is still over 150 ms.
3. **Speed settings in the decoder** (no screen or menu change in this job): a config with the number of passes, the candidate cap, the Fano cycle cap and the drift range, defaulting to today's values, with a host test that each one takes effect. Say in the report what each costs in hits and saves in time on the host.

Keep the slices at 3 ms or less on the host and the work bound tests from wspr-glue-2 passing.

## Leave alone

The fork (`uhsdr/`), the screens, the keys, `tools/`, `firmware/txpolicy/`, the TX path and PTT, the store. No device, no USB serial port. No code copied from another project unless its licence lets it into a GPLv3 fork (name it and its licence in the report). Scratch files under `$CLAUDE_JOB_DIR/tmp/wsp-*`. Another job, mode-menu, works at the same time on the keys and the mode glue.

## Checks

`test_wspr` by name any time, with its timing lines. `make -s -C firmware check test` once at the end, after `flock -w 590 ~/Work/pmr171-open-source/build/merge-check.lock true` in the same command; if that wait times out, don't wait again: commit, push and hand back with it listed as not run. No ARM build (the coordinator's merge check does it). Run each in the foreground with a `timeout` above its length. Commit and push after each item.

## Report

`docs/reports/wspr-speed.md`, at most 25 lines: each item with commits and tests (by name, with counts), the whole decode and the longest slice on the host before and after, the decode table (SNR at 50% decoded) before and after, what each speed setting costs and saves, arena bytes, Next. Branch pushed. Hand back at most 5 lines.
