# review-fixes: night-review's findings, and its three unsettled points

Agent: pmr171-dev, Opus high (TX state, key material on disk, the link's replies). Call budget 60, hard: 12 for reading, 28 for the code and tests, 9 for the builds, 11 for checks and the report. Run times on this busy machine: a build 3-6 min; run each long one detached with a summary file and wait on it yourself in calls of at most 280 s. Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026): every claim with its source. Written 11 Dec 2026 by the coordinator.

## Why
`git show origin/night-review:docs/reports/night-review.md` (read it whole): five findings and three points it couldn't settle in merges 21-25.

## Start
Worktree `/home/user/Work/pmr171-wt/review-fixes`, branch `review-fixes` in both repositories (based on merge 25). Read the review, then the code it names.

## What to do, in this order
1. **CAT frequency set while keyed** (review, Not settled 3): does a CAT 0x09 in TX move the TX frequency (read the main loop's handling of `df.tune_new` in TX, file:line)? If it can, refuse it in TX as the link does (`pmr171_oproto_glue.c:400`-`:403`), with a host test; if it can't, say why. Either way no path may move TX outside the user's TX range while keyed.
2. **Key bytes on disk** (finding 1): `settings-read` must not leave a dump holding key slots on disk when stopped by a signal or `timeout`. Best: read the sectors into memory (no file); otherwise a 0700 folder, SIGTERM, SIGINT and SIGHUP handlers and `atexit` that remove it, with a test that kills the row mid-read and finds no file. Check the other rows that dump sectors 10-13 the same way and treat them alike.
3. **KEY_DONE after a short press has acted** (finding 2): due only after the key scan has handled the press and release; host test.
4. Findings 3, 4 and 5 (the link's lows): fix each, or say why not; host tests.
5. Settle, by reading: whether the settings load runs after the board is detected (review, Not settled 2: if not, `Pmr171Tune_Clamp` at load uses the unknown board's range: fix the order or the check); and how long a CAT frequency set's reply now takes against Hamlib's timeout for model 40001 (Not settled 1: estimate from the code, say what a radio row would measure).
Each test fails with its line taken out. TX range, TX lock and every protection hold.

## Leave alone
`firmware/txcarrier/`, the calibration code, `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`, `vendor/`, `swd/`. No device, no flash write, no key-up. A file you change that this brief's checks don't name: search the build files and check scripts for its name and run the harnesses found. A new fork call the panel can reach gets a stub in `tools/panelsim/main/stubs.c`. Scratch under `$CLAUDE_JOB_DIR/tmp/rf-*`; never put key bytes in scratch.

## Checks and report
On your final code: `tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-rx`, one build per image (rc 0, warnings at most 36, guards ok, bank 1 free stated), the host tests you touched with their mutants (each under `tools/capped.sh`, as the Makefile runs them), `tools/capped.sh python3 -I -m pytest -q tools/swd pmr171` and `node --test web/test/` if those changed. The full `make check test` and panelsim are the coordinator's. Commit and push after each item, in both repositories where both change. Report `docs/reports/review-fixes.md`, at most 25 lines, with the receive-only radio rows that would confirm each item. Hand back at most 4 lines: anything touching TX first.
