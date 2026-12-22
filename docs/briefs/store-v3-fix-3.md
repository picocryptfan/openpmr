# store-v3-fix-3: store-v3-review's three should-fix findings and note 5

Agent: pmr171-dev, Opus high (the stores and a TX refusal). Call budget 45, hard: 6 for reading, 20 for the fixes and host tests, 15 for checks (mostly waiting), 4 for the report. `test_chs2` about 8 min, `make test check` about 17 min, panelsim over 10 min, a build 3-6 min: run them in one detached script with a summary file (one build at a time) and wait in calls of at most 280 s; keep 3 calls to stop everything by its process group if the budget runs out, and name what didn't finish. Never guess (a hard rule since 8 Dec 2026): every claim with its source. Never print, copy or keep key slot bytes. Written 11 Dec 2026 by the coordinator.

## Why
`docs/reports/store-v3-review.md` (branch `store-v3-review`, f7f0f9b1: `git show f7f0f9b1:docs/reports/store-v3-review.md`): nothing must be fixed before the radio run; fix before the test release: (1) a migrated store can pass the ext reserve (`chs2.c:576-580`, `chs2_put` passes dx 0), so new channels can leave no room for a setting or key save (e.g. layout 3, 776 channels with 773 16-byte exts); (2) a read-only store with no CHS2 copy (store-v2's 0x82 base) loads defaults and doesn't block TX (`pmr171_chan_glue.c:334`; fix: return 0 only with `chs2_in_use`); (3) review 3 finding 5's hang count never fires: `Pmr171Power_HoldEarly` clears RCC_RSR (`main.c:137`) before `WdgBoot` reads it (`pmr171_fault.c:115`); note 5: HELLO_ACK bit 30 is fixed at the link's first Poll, so a migration a later save completes leaves it clear until a restart.

## Start
Worktrees `/home/user/Work/pmr171-wt/store-v3-fix-3` and its `uhsdr/`, branch `store-v3-fix-3` in both (main 6f8c7ac3, fork 5fc062ac). Read the review's findings 1-3 and note 5 in full, then the code each names.

## What to do
1. Finding 1: the reserve holds for any store, a migrated one included: a save that would leave less room than every setting and key needs is refused or the store copies first; say which and why. Host test with the review's example; it fails with the fix taken out.
2. Finding 2: a read-only store with no CHS2 copy refuses TX with reason 17 and says why on screen, as a closed store does; a healthy CHS2 store never gets 17. Host tests both ways.
3. Finding 3: `WdgBoot` sees the reset cause (read the copy `HoldEarly` keeps, `pmr171_diag.rcc_rsr`, or read before the clear); the hang count counts a watchdog reset and nothing else. Host test or, if only the fork has it, say how the radio run will show it (review's radio run item 5).
4. Note 5: HELLO_ACK's CHS2 bit follows the store's state at each HELLO, not only the first Poll. Test.
5. Checks on the final commit: `make -C firmware test check`, `tools/build-uhsdr.sh firmware-pmr171` then `firmware-pmr171-rx` (rc 0, warnings at most 36, layout ok, bank 1 free), panelsim (all scenes), `tools/capped.sh python3 -I -m pytest -q tools/swd`, `node --test web/test/`, the `pmr171/` tests.

## Leave alone
Every other TX rule and protection, calibration and the serial EEPROM, sectors 0, 14, 15, `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`, `vendor/`, `swd/`. No device. A new fork call the panel can reach gets a stub in `tools/panelsim/main/stubs.c`. Scratch under `$CLAUDE_JOB_DIR/tmp/sv3f3-*`.

## Report
Add a `## store-v3-fix-3` section to `docs/reports/store-v3.md` (at most 12 lines): each finding's fix and test, the checks. Commit and push after each item, in both repositories (`git push -u origin store-v3-fix-3` the first time in each). No process of yours left running. Hand back at most 3 lines, naming every check not run.
