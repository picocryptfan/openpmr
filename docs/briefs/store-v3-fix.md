# store-v3-fix: test_menuwalk's failure from the Reset store row, then every check on the final commit

Agent: pmr171-dev, Opus high (the settings table and the store branch's last checks). Call budget 35, hard: 5 for reading, 8 for the fix and its test, 18 for the checks (mostly waiting), 4 for the report. Run times on this busy machine: a build 3-6 min, `test_chs2` about 8 min, `pytest tools/swd` about 9 min, panelsim over 10 min. Start them in one detached script with a summary file (one build at a time) and wait on it in calls of at most 280 s; if your budget can't cover the wait, stop each process by its group and name it not run. Never guess (a hard rule since 8 Dec 2026): every claim with its source. Written 11 Dec 2026 by the coordinator.

## Why
`test_menuwalk` passes on master fa938dc4 and fails on store-v3 63b32bfb and store-v3-2 at `test/test_menuwalk.c:330-331` (`order && parents && unique`; `rows == ST_ROWS - 2u && groups == 13`). Inference, to check: store-v2's "Reset store" row (`{ ST_KEY_NONE + 50, 10, ST_ACTION, ... }`, `firmware/settings/settings.c:620`, `ST_R_RESETSTORE` in `settings.h:106`) sits at the end of the table, after group 12's rows, so the walk sees group 10 after 12; and it is shown only while the store is closed. `docs/reports/store-v3.md` § store-v3-2 lists the checks not yet run on the final commit.

## Start
Worktrees `/home/user/Work/pmr171-wt/store-v3-fix` and its `uhsdr/`, branch `store-v3-fix` in both (on store-v3-2: main 3ddfe622, fork 5fc062ac). Read by search: `test/test_menuwalk.c:290-340`, `menuwalk/menuwalk.c` (how it orders groups and which rows it leaves out), `settings.c`/`settings.h` around group 10's rows and the Reset store row, how `ua_state_t store_closed` hides the row (`firmware/uiapps/`), and `docs/reports/store-v3.md`.

## What to do
1. Find the cause and fix it where the table is wrong (most likely: the row and its `ST_R_` name moved to the end of group 10, so table and enum stay in step), not by loosening the test. If the walk's row count changes because the row is hidden while the store is open, update the expectation with a comment saying why. The menu and the Settings app show the row only while the store is closed, as before. Every test that indexes `ST_R_` rows still passes.
2. On the final commit: `make -C firmware test check` (under `tools/capped.sh`, all of it), `tools/build-uhsdr.sh firmware-pmr171` then `firmware-pmr171-rx` (rc 0, warnings at most 36, layout ok, bank 1 free), panelsim, `tools/capped.sh python3 -I -m pytest -q tools/swd`, `node --test web/test/`, `node tools/page-load.js`, the `pmr171/` tests.

## Leave alone
Everything but the table, its enum and the test's expectation; `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`, `vendor/`, `swd/`. No device. Scratch under `$CLAUDE_JOB_DIR/tmp/sv3f-*`.

## Report
Add a `## store-v3-fix` section to `docs/reports/store-v3.md` (at most 10 lines): the cause with its evidence, the fix, each check's result. Commit and push after each item, in both repositories (`git push -u origin store-v3-fix` the first time). Before handing back, no process of yours is left running. Hand back at most 3 lines, naming every check not run.
