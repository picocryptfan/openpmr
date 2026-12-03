# arq-burst-3: the DATAC0 reading check made honest, the rising case on multipath, and a false burst end on DATAC4

Agent: pmr171-dev, Opus high (a protocol the radio will key TX for). Call budget 36, hard: about 4 for reading, 8 for item 1, 12 for item 2, 6 for item 3, the last 6 for checks and the report. Items in this order; stop an item that grows past its share plus 3 and put it in Next. Written 3 Dec 2026 14:15 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/arq-burst-3`, branch `arq-burst-3` in main (from `arq-burst-2`, b05b1b7) and the fork (`uhsdr/`; not changed). Read `docs/reports/arq-burst.md` (30 lines: the burst receiver, now on by default, and the arq-burst-2 Next) and `docs/arq-design.md` §2 "Turns, acks and retries". Search, don't read whole files: `firmware/test/test_datac.c` (`mpp()`, the 3-burst DATAC0 reading check at 4 dB, how noise is seeded), `firmware/test/test_arqmodem.c` (the rising and falling cases, how each over's channel is applied), and the postamble match in `firmware/datac/datac.c`.

## What to do

1. **The 3-burst DATAC0 reading check at 4 dB** (test_datac runs in `make test` and so in every merge check): one run read 5.1 against ±1. Measure its spread over at least 20 seeds, then more bursts or a bound from that spread, and say which and why. Never widen a bound only to pass. The same look at any other reading check in test_datac that sits within its noise.
2. **The rising and falling cases on multipath:** test_datac's MPP channel on each over in test_arqmodem's harness: the top step reached, retries, air time, collisions and bad frames beside the AWGN run. Where MPP shows a step rule in §2 is wrong, say so with the numbers; change §2 only with a test that fails before. Keep `make arqmodem` under about 2 minutes of PC time (an MPP run of its own target if it would go over).
3. **A false burst end:** the postamble match (3 in 4 bits) ends a DATAC4 burst early when a data frame's bits pass it by chance (about 1 in 270 by the report). Count it over many bursts on AWGN and MPP; if it costs more than a resend now and then, make the match stricter (more bits, or the match only after the frame's CRC fails) with a test that fails before.

## Leave alone

The fork (`uhsdr/`), `firmware/third_party/codec2` (nothing edited in the submodule), the TX path, `firmware/oproto/`, `firmware/cwtext/`, `firmware/olivia/`, `web/`, the radio's flash store, cryptdata version 2, sectors 0, 14 and 15, the serial EEPROM, `tools/swd/`. No codec2 code copied into our files. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch files under `$CLAUDE_JOB_DIR/tmp/b3-*`, never `/tmp`. Stop every run you start before you hand back.

## Checks

By-name host tests any time (`test_busy`, `test_datac`, `run-arq run-arqsim run-arqx run-cryptdata` if anything they build changes); `make -C firmware arqmodem` after items 2 and 3 (about 105 s: run it in the foreground with the Bash tool's timeout above its length). Host builds of codec2 at `-j2` (the machine is shared). Skip `make test`, but run `make -s -C firmware check` once at the end. No `tools/build-uhsdr.sh`, `merge-check.sh` or panelsim. Commit and push after each item (`git push -q -u origin arq-burst-3` the first time). One commit per change: never a test file in the report's commit.

## Report

`docs/reports/arq-burst-3.md` (arq-burst.md is full), at most 22 lines: item 1's spread and choice, the MPP table beside AWGN, the false-end count and what was done, rules changed in §2, the check counts before and after, PC time of `make arqmodem`, Next. Commit it alone. Branch pushed. Hand back at most 4 lines.
