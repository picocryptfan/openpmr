# review-fixes-2: KEY_DONE after a short press acts, the link's three lows, the model answer before the settings load

Agent: pmr171-dev, Opus high (the link's replies, the start-up order). Call budget 45, hard: 8 for reading, 20 for the code and host tests, 9 for the builds, 8 for checks and the report. Run times on this busy machine: a build 3-6 min; run each long one detached with a summary file and wait on it yourself in calls of at most 280 s. Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026): every claim with its source. Written 11 Dec 2026 by the coordinator.

## Why
`docs/reports/review-fixes.md` (read it whole) left, from `git show origin/night-review:docs/reports/night-review.md`: finding 2 (a short press's KEY_DONE goes out before the key scan acts: `pmr171_oproto_glue.c:1597`-`:1609`, `oproto_keydone_due`), findings 3, 4 and 5 (HELLO sends the new session an ERROR for the old session's key; ERROR 7 can replace a KEY_DONE for a turn that already moved; a RELEASE of a key the link isn't holding waits for the held key); and the saved model answer (id 671) applied after the settings load, so the load's tune clamp may use the wrong model's range.

## Start
Worktree `/home/user/Work/pmr171-wt/review-fixes-2`, branch `review-fixes-2` in both repositories (based on review-fixes). Read the two reports, then the code they name and the link's host tests (`firmware/test/test_oproto.c`, the send-glue tests).

## What to do, in this order
1. The model answer is known before the settings load uses `Pmr171Tune_Clamp` (or the load's clamp doesn't depend on it): file:line, a host test where one can be written.
2. Finding 2: KEY_DONE for a press is due only after the scan has handled it. Host test.
3. Findings 3, 4, 5: fix each, or say why not. Host tests.
Each test fails with its line taken out. TX range, TX lock and every protection hold; no key reachable by the link may key the radio that can't today.

## Leave alone
`firmware/txcarrier/`, `firmware/txswitch/`, the calibration code, `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`, `vendor/`, `swd/`. No device, no flash write, no key-up. A file you change that this brief's checks don't name: search the build files and check scripts for its name and run the harnesses found. A new fork call the panel can reach gets a stub in `tools/panelsim/main/stubs.c`. Scratch under `$CLAUDE_JOB_DIR/tmp/rf2-*`. Docs and code in separate commits.

## Checks and report
On your final code: `tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-rx`, one build per image (rc 0, warnings at most 36, guards ok, bank 1 free stated), the host tests you touched with their mutants (each under `tools/capped.sh`, as the Makefile runs them), `tools/capped.sh python3 -I -m pytest -q pmr171` and `node --test web/test/` if the clients changed. The full `make check test` and panelsim are the coordinator's. Commit and push after each item, in both repositories where both change. Report `docs/reports/review-fixes-2.md`, at most 20 lines, with the receive-only radio rows that confirm each item. Hand back at most 3 lines.
