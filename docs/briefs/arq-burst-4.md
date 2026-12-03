# arq-burst-4: DATAC4 bursts on multipath (lost frames or a broken counter), and the reading check by mode

Agent: pmr171-dev, Opus high (the burst receiver is on by default and the radio will key TX for ARQ). Call budget 30, hard: about 3 for reading, 15 for item 1, 7 for item 2, the last 5 for checks and the report. Items in this order; stop an item that grows past its share plus 3 and put it in Next. Written 3 Dec 2026 14:43 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/arq-burst-4`, branch `arq-burst-4` in main (from `arq-burst-3`, 52d59a9) and the fork (`uhsdr/`; not changed). Read `docs/reports/arq-burst-3.md` (its item 3, item 1 and Next). Search, don't read whole files: `firmware/test/test_datac.c` (`--post` at 415, `--spread`, `mpp()`), the burst receive path in `firmware/datac/datac.c` (the postamble and UW ends, how the next burst's search starts).

## What to do

1. **DATAC4 bursts on MPP:** arq-burst-3 counted 208 of 400 bursts cut short after the first frame at 15 dB (none of 600 on AWGN), and the losses only moved when the postamble end was switched off, so either `--post` feeds the receiver wrongly (its suspicion: each burst's window, the gap before new payloads) or the receiver loses frames 2 to 4 on multipath. Find which with the smallest test that tells them apart (one burst, fed whole, on a fixed fade, with and without a gap; the same burst through test_arqmodem's MPP path, which had 0 and 2 CRC bad). If it's the tool, fix it and give the true counts on MPP at 6 and 15 dB. If it's the receiver, a test that fails before, then the fix; if the fix is large, stop and write it up in Next with the numbers. The postamble match (3 in 4 bits) is changed only with a test that fails before.
2. **The reading check by mode:** test_datac's 3-burst reading check (DATAC0 fails ±1 dB on 9 of 24 seeds; arq-burst-3's 8-burst change failed the plain seed on DATAC13). Pick bursts and a bound per mode from `--spread 24 N` per mode, with DATAC13's single-burst tail counted, check the plain run's seed passes, then commit. Never widen a bound only to pass; say each mode's bursts, bound and why.

## Leave alone

The fork (`uhsdr/`), `firmware/third_party/codec2` (nothing edited in the submodule), the TX path, `firmware/oproto/`, `firmware/cwtext/`, `firmware/olivia/`, `web/`, the radio's flash store, cryptdata version 2, sectors 0, 14 and 15, the serial EEPROM, `tools/swd/`. No codec2 code copied into our files. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch files under `$CLAUDE_JOB_DIR/tmp/b4-*`, never `/tmp`. Stop every run you start before you hand back.

## Checks

By-name host tests any time (`test_datac`, `test_busy`; `run-arq run-arqsim run-arqx run-cryptdata` if anything they build changes). `make -C firmware arqmodem` and `arqmodem-mpp` once at the end if `datac.c` changed (about 80 s each: in the foreground with the Bash tool's timeout above its length). Host builds of codec2 at `-j2` (the machine is shared). Skip `make test`, but run `make -s -C firmware check` once at the end. No `tools/build-uhsdr.sh`, `merge-check.sh` or panelsim. Commit and push after each item (`git push -q -u origin arq-burst-4` the first time). One commit per change: never a test file in the report's commit.

## Report

`docs/reports/arq-burst-4.md`, at most 20 lines: item 1's cause and the true counts on MPP and AWGN, what changed and its commits; item 2's bursts and bounds per mode and why; the check counts before and after; PC time of the arqmodem runs; Next. Commit it alone. Branch pushed. Hand back at most 4 lines.
