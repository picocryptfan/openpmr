# tuner-2: the search's four misses, the stock's order compared, the stock's tune carrier and trip, TUNER_STATE

Agent: pmr171-dev, Opus high (TX keying and protections). Call budget 36, hard: about 4 for reading, 12 for item 1, 6 for item 2, 6 for item 3, 4 for item 4, the last 4 for the report. Items in priority order; stop an item that grows past its share plus 4 and put it in Next. Written 3 Dec 2026 02:21 UTC by the coordinator; restarted 3 Dec 2026 02:35 UTC: the first run was stopped part way through item 1, and its uncommitted changes to `firmware/tuner/tuner.c` and `tuner.h` (a second start, coarse sizes) are in the worktree: read `git diff` first and keep what works. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/tuner`, branch `tuner` (main only; the fork is read, never changed), at 585608c, your own earlier job's. Read `docs/reports/tuner.md` (all) and `docs/briefs/tuner.md` (Leave alone and Checks hold for this job too). Search `firmware/tuner/` and `firmware/test/test_tuner.c`; don't read them whole.

## What to do

1. **The four misses:** `test_tuner` fails 8 checks: 1-800j at 21.2, 28.5 and 50.2 MHz and 600+300j at 28.5 MHz are matchable but missed. Fix the search (for example a second start from each side's coarse best, or more coarse levels), never the test or its ground truth; keep the reading count low and give the new average and maximum. `test_tuner` 0 failed.
2. **The stock's order, simulated:** the stock's search as traced (each inductor alone, keep the best, then capacitors one by one kept when better, stop at the first reading under the limit) run on the same loads: how many each reaches within 1.5 and the accept limit, readings average and maximum, beside ours. Keep ours only if it does better; say so with the figures.
3. **The stock's tune carrier and trip** (static, through `tools/stock-ana.sh` as before, no device): the power, mode and keying during a tune, its time limit, and whether the stock's SWR trip (VSWR-THRESHOLD, 25 results in a row) is held off or still acts while tuning (state 2). Each with how sure. `docs/stock-firmware.md`'s tuner bullet gets it in our own words.
4. **TUNER_STATE** in `firmware/oproto/`: message id 0xA8 and capability bit 23 (kept for this job), additive, a push like HOP_STATE (state 0/1/2, the band, the last SWR x100, the readings used, the end reason), with its encode and decode test and `docs/protocol.md` in the same words as the other pushes.

The trip during a tune stays as built (the SWR trip ends a tune) until the owner decides; put what item 3 finds beside your recommendation in the report.

## Leave alone

As `docs/briefs/tuner.md` says. Another job, keys-screen, works in the fork, `web/` and `firmware/oproto/` (the KEY messages): add to shared lists so a merge keeps theirs too. Scratch files under `$CLAUDE_JOB_DIR/tmp/tu-*`.

## Checks

`test_tuner`, `test_txpolicy`, `test_txprotect` and `test_oproto` by name any time. `make -s -C firmware check test` once at the end, after `flock -w 590 ~/Work/pmr171-open-source/build/merge-check.lock true` in the same command; if that wait times out, don't wait again: commit, push and hand back with it listed as not run. Each in the foreground with a `timeout` above its length. Commit and push after each item.

## Report

Rewrite `docs/reports/tuner.md` in place, at most 30 lines: keep the trace and core sections current, add each item here with commits and tests (by name, with counts), the two searches' figures side by side, the stock's tune carrier and trip with how sure, TUNER_STATE's fields. Branch pushed. Hand back at most 4 lines.
