# noise-tools: NR, NB and notch that do what the owner asked, host-tested (roadmap 14)

Agent: pmr171-dev, Opus high (receive DSP in the fork). Call budget 44, hard: about 8 for reading, 24 for the code and tests, 6 for the checks, the last 6 for the report. Items in priority order; stop an item that grows past 12 calls and put it in Next. Written 3 Dec 2026 01:42 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/noise-tools`, branch `noise-tools` in main and in the fork (`uhsdr/`), from master 03b2af7 (local commits not yet on origin's master; your branch push carries them) and fork c71d7f17. Read `docs/roadmap.md` item 14 (line 47) in full, the noise parts of `docs/reports/rx-dsp.md` and `docs/reports/rx-panels.md` (search NR, NB, notch, PEAK), and `docs/next-jobs.md` line 11. Then search, don't read whole files: in the fork, UHSDR's two NRs (the LMS one and the spectral one; search `nr_`, `spectral`, `NR_`, `alternateNR`, `ts.dsp`), the noise blanker (`nb_`, `NoiseBlanker`), the notch and peak (`notch`, `peak`, `ANR`), where each is switched on per mode, and how `firmware/` already builds a piece of fork DSP for a host test (search `firmware/Makefile` for a fork source path).

## Why

The owner, 30 Nov 2026: the stock's NB "seems to do nothing"; its NR "sounds underwater everywhere" (UHSDR's LMS NR at 160 of 200); PEAK is unclear. Asked 29 Nov 2026: a choice of UHSDR's two NRs with their settings, the NB's threshold and time constant, a manual notch with its width, each mode keeping its own settings.

## What to do

1. **NB that shows its work:** a count of blanked pulses the screens and the apps can read, the threshold and time constant as settings, and a host test on made-up impulse noise (ignition-like trains, 50/60 Hz power-line bursts, an electric-fence tick each second) over a tone and over speech-shaped noise: pulses found, blanked, the tone kept.
2. **NR choice:** both of UHSDR's NRs selectable per mode with their settings; a gentler default for the LMS one; a host test that runs each on a tone in white noise and reports the SNR gain and a measure of the watery sound (for example the variance of the residual noise floor between frames). Judging by ear is the owner's, later: say what to listen for in the report.
3. **Manual notch** with a frequency and width, beside the automatic one; **PEAK** renamed for what it does (a CW tone filter that follows the CW pitch) everywhere the screens and the protocol name it. Host tests for the notch's depth and width.
4. **Settings rows and protocol:** each new setting as a row with range and default following how other DSP rows are added (new ids only, no store format change, never reuse a reserved id such as 553), each mode keeping its own; the NB count and the NR choice in the protocol's state the apps read (additive). Screens only as far as the existing DSP panel shows them; a panelsim scene of the panel with the new rows.

## Leave alone

The TX path and PTT, the store's format, sectors 0, 14, 15, the serial EEPROM, `tools/swd/`. No device, no USB serial port. Another job, crypt-keys, works in `firmware/crypt/`, `firmware/oproto/`, `web/` and may add a Keys screen in the fork: add to shared lists (`firmware/Makefile`, `check.py`, oproto's tables) so a merge keeps theirs too; oproto message ids 0xA0-0xA5 and capability bits 19-21 are taken. No code copied into our files from outside the fork: UHSDR's own code is ours to change; if WDSP's EMNR or another outside NR looks better, say so in Next with its licence, don't bring it in. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch files under `$CLAUDE_JOB_DIR/tmp/nt-*`. No audio or PNG files committed.

## Checks

By-name host tests any time (your new ones, `test_menuwalk`, anything you touch). Panelsim, the ARM builds and `make check test` each wait for the build lock in the same command: `flock -w 590 ~/Work/pmr171-open-source/build/merge-check.lock true`, once; if it times out, don't wait again: commit, push, hand back with those listed as not run. Then panelsim `check.py` (timeout 590 s) all scenes passing with no covers and no new fork warning; `tools/build-uhsdr.sh firmware-pmr171-rx` and `tools/check-pmr171-layout.sh build/uhsdr/fw-i40h7-pmr171-rx.elf` (that exact file); `make -s -C firmware check test` once at the end. Each in the foreground with a `timeout` above its length. Commit and push after each item, the fork first.

## Report

`docs/reports/noise-tools.md`, at most 25 lines: each item with commits and tests (by name, with counts); the NB's figures on each noise; each NR's SNR gain and watery measure; the notch's depth and width; the new rows and ids; what the owner should listen for; free flash bytes of the receive image; Next. Branches pushed. Hand back at most 4 lines.
