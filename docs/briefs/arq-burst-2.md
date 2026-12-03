# arq-burst-2: the burst receiver on by default, the rising case on multipath, and the DATAC0 reading check

Agent: pmr171-dev, Opus high (a protocol the radio will key TX for). Call budget 44, hard: about 4 for reading, 20 for item 1, 10 for item 2, 4 for item 3, the last 6 for checks and the report. Items in this order; stop an item that grows past its share plus 3 and put it in Next. Written 3 Dec 2026 13:48 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/arq-burst-2`, branch `arq-burst-2` in main (from `arq-burst`, 52d23f3) and the fork (`uhsdr/`; not changed). Read `docs/reports/arq-burst.md` (18 lines: what the burst receiver broke and Next) and `docs/arq-design.md` §2 "Turns, acks and retries". Search, don't read whole files: `firmware/datac/datac.c` (the `DATAC_RX_BURST` parts and the UW end), `firmware/test/test_busy.c` lines 162, 246 and 268 (the three checks it broke), `firmware/test/test_datac.c` (`mpp()`, the 3-burst DATAC0 reading check) and `firmware/test/test_arqmodem.c` (the rising case, cdff7ef's change that 7fb7381 reverted).

## What to do

1. **The burst receiver:** make it end a burst without losing what follows: three DATAC3 bursts back to back (test_busy 246), noise at 65 dB (162), stale and fresh frames around a key-up (268). Find each one's cause first, then the fix (for example: on a UW fail, search again over the modem frames since the last packet's end, or test for the next preamble as codec2's own search does). Then test_busy whole with it on, test_arqmodem on `datac_send_burst` (cdff7ef's change), and the receiver on by default with `DATAC_RX_BURST` gone. If it can't pass every check, leave it off, say why, and keep the default build as it is.
2. **The rising case on multipath:** the harness in test_arqmodem with test_datac's MPP channel on each over, rising and falling: the top step reached, retries, air time, collisions and bad frames beside the AWGN run. Where MPP shows a step rule in §2 is wrong, say so with the numbers; change §2 only with a test that fails before.
3. **The 3-burst DATAC0 reading check at 4 dB:** it sits near its noise (one run read 5.1 against ±1). Make it honest: more bursts, or a bound from the spread measured over seeds, and say which and why. Never widen a bound only to pass.

## Leave alone

The fork (`uhsdr/`), `firmware/third_party/codec2` (nothing edited in the submodule), the TX path, `firmware/oproto/`, `firmware/cwtext/`, `firmware/olivia/` (another job's), `web/`, the radio's flash store, cryptdata version 2, sectors 0, 14 and 15, the serial EEPROM, `tools/swd/`. No codec2 code copied into our files. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch files under `$CLAUDE_JOB_DIR/tmp/b2-*`, never `/tmp`. Stop every run you start before you hand back.

## Checks

By-name host tests any time (`run-arq run-arqsim run-arqx run-cryptdata`, `test_busy`, `test_datac`); `make -C firmware arqmodem` after items 1 and 2 (about 95 s: run it in the foreground with the Bash tool's timeout above its length). Host builds of codec2 at `-j2` (the machine is shared). Skip `make test`, but run `make -s -C firmware check` once at the end. No `tools/build-uhsdr.sh`, `merge-check.sh` or panelsim. Commit and push after each item (`git push -q -u origin arq-burst-2` the first time). One commit per change: never a test file in the report's commit.

## Report

`docs/reports/arq-burst.md`: an "arq-burst-2" section, at most 14 lines, keeping the file at most 34: each test_busy case's cause and fix with its commit, whether the receiver is on by default, air time saved on the rising case, the MPP table beside AWGN, item 3's choice, rules changed in §2, the check counts before and after, PC time of `make arqmodem`, Next. Branch pushed. Hand back at most 4 lines.
