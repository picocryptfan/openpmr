# review-cw: review of the CW glue that keys TX (typed CW, the PTT hook, the beacon) and the Koch sender

Agent: pmr171-dev, Opus xhigh (a review of fork code that keys the transmitter, before the owner's first TX tests of it). Call budget 34, hard: about 6 for reading, 20 for the review, 4 for checks, the last 4 for the report. Written 3 Dec 2026 12:15 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/review-cw`, branch `review-cw` in main (from `cw-glue-2`, 1b6a502) and the fork (`uhsdr/`, from `cw-glue-2`, 1e1fea05; not changed). The code under review is the fork's `git diff 67b5be95..1e1fea05` (16 files, about 560 lines: `drivers/pmr171/pmr171_cwtext_glue.c` and `.h`, `pmr171_koch_glue.c` and `.h`, and the calls into them from `cw_gen.c`, `audio_driver.c`, `pmr171_bt_glue.c`, `pmr171_cat_glue.c`, `pmr171_oproto_glue.c`, `uhsdr_main.c` and the menu files) and main's tests for it (`git diff 67586eb..1b6a502 -- firmware`). Read `docs/reports/cw-glue.md` (both sections) and `firmware/cwtext/cwtext.h`. Read the code under review in full; search, don't read, everything else (how UHSDR keys TX: `RadioManagement_Request_TxOn`, `CwGen_ProcessStraightKey`, the TX timeout, `Pmr171TxPolicy_Check`).

## What to look for, worst first

1. **TX that doesn't stop:** a path where keying or a TX request outlives what should end it (the operator's PTT, session end, control taken back, a mode change, a protection trip, the TX timeout, TX refused); a stuck key-down (the key left down across a cancel, an abort or a TX drop); the beacon or typed CW starting with no operator action (at boot, after a settings load, after a reconnect); the Koch sender reaching TX in any state.
2. **Concurrency:** state shared between the main loop, the audio interrupt and whatever context `ptt()` in the BT glue and the CAT glue run in, each access checked (the IRQs-off sections, a read torn across a tick, a cancel racing a step); nothing the audio interrupt reads in `.bank2_ro` (layout check 5).
3. **The TX policy:** TX lock and the TX range checked for every send, as for a hand key, including the beacon's later passes and DFCW's 5 Hz shift at a range edge.
4. **The rest:** the receive-only image (nothing that keys TX built in it; the stubs right), the settings rows (ids 662-666, ranges, defaults, a bad stored value), the menu rows, memory and time in the interrupt.

For each finding, try to prove it with a host test in scratch (`$CLAUDE_JOB_DIR/tmp/rc-*`, built by hand with `cc`, or a case added in scratch to a copy of `test_cwtext_glue`), never in `firmware/test/`: a finding with a failing test is CONFIRMED, one without is PLAUSIBLE. No fixes in the code: a later job fixes them from your report.

## Leave alone

Every source file: this job reads and reports. `firmware/datac/`, `firmware/arq/`, `web/`. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch only under `$CLAUDE_JOB_DIR/tmp/rc-*`, never `/tmp`.

## Checks

`make -C firmware build/test_cwtext_glue build/test_send_glue` and run them, and `make -s -C firmware check`. Skip `make test`. The coordinator's merge checks hold the build lock: no `tools/build-uhsdr.sh`, `merge-check.sh` or panelsim.

## Report

`docs/reports/review-cw.md`, at most 36 lines: each finding with its severity (high: TX that doesn't stop or starts unasked, a crash or a hang; medium: wrong behaviour a user would notice; low: the rest), CONFIRMED or PLAUSIBLE, file and line, the failure in one sentence, and the fix in one sentence. Then what you checked and found sound, in a few lines, and whether the owner's three radio tests in `docs/reports/cw-glue.md` are safe to run as written. Commit it alone, push (`git push -q -u origin review-cw`). Hand back at most 4 lines.
