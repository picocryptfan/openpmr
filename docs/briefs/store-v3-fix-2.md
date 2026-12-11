# store-v3-fix-2: panelsim's 10 Reset store scenes, then the two builds

Agent: pmr171-dev, Opus high (the store's screens). Call budget 35, hard: 10 for reading and tracing, 10 for the fix, 12 for panelsim and the builds (mostly waiting), 3 for the report. Panelsim takes over 10 min and a build 3-6 min: start them in one detached script with a summary file (one build at a time) and wait on it in calls of at most 280 s; keep 3 calls to stop everything by its process group if the budget runs out, and name what didn't finish. Never guess (a hard rule since 8 Dec 2026): every claim with its source. Written 11 Dec 2026 by the coordinator.

## Why
`docs/reports/store-v3.md` § store-v3-fix: on store-v3-fix d4dab721 (the Reset store row second in group 10, after Firmware update), every check passes but panelsim: 130/140, the 10 failing are the Reset store scenes from store-v2 (rsopen "the press did not ask for the firmware update"; rsask, rsno, rsyes, rsout, rsleft, rslong, rsenc, rslink, rsrestore "store closed: the question is not up"). They were written on store-v2's 7 Dec base; master's Settings app and its System group changed a lot since (menu-out and the settings groups). Moving the row didn't change them, so their cause is not known.

## Start
Worktrees `/home/user/Work/pmr171-wt/store-v3-fix-2` and its `uhsdr/`, branch `store-v3-fix-2` in both (main 0378aee7, fork 5fc062ac). Read by search: the rs scenes in `tools/panelsim/main/sim_main.c` (around :779) and how they close the store and reach the row; how the Settings app lists System's rows and hides Reset store while the store is open (`firmware/uiapps/uiapps.c:232`, `store_closed`); how a scene ran on store-v2 (`git show origin/store-v2:tools/panelsim/main/sim_main.c`) against master's group 10 today.

## What to do
1. Find why each failing scene fails (one cause may cover all 10), with evidence: the key path, the row reached, the screen state read.
2. Fix where the fault is: if the scenes assume store-v2's old System list, bring them to today's list (each scene still checks what it was written to check: the question shows only while the store is closed, No leaves it, Yes erases and restarts, the link and the encoder paths, restore); if the app or the row is wrong, fix that instead and say why. Don't weaken a check.
3. On the final commit: panelsim (all 140 scenes), `make -C firmware test` for any test touching the files you changed, `tools/build-uhsdr.sh firmware-pmr171` then `firmware-pmr171-rx` (rc 0, warnings at most 36, layout ok, bank 1 free).

## Leave alone
The store's logic (`firmware/chanstore/`, `uhsdr_flash.c`), TX, calibration, `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`, `vendor/`, `swd/`. No device. Scratch under `$CLAUDE_JOB_DIR/tmp/sv3f2-*`.

## Report
Add a `## store-v3-fix-2` section to `docs/reports/store-v3.md` (at most 10 lines). Commit and push after each item, in both repositories. No process of yours left running. Hand back at most 3 lines, naming every check not run.
