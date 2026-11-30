# runner-fixes-2: runner-review's three fix-before-release items

Brief: `docs/briefs/runner-fixes-2.md`. Base `361c5c5` (local `master`). Code `60fa96a`, docs in the next commit. No device calls, no `openocd` against the probe, no fork changes. Written 30 Nov 2026 09:02 UTC.

## Items (code in `60fa96a`: `tools/swd/run.py`, `test_run.py`, `standin_openocd.py`)
1. **`flash-boot-test` stops when its read session fails.** `write_before` now takes the row and returns the session's error. For `flash-boot-test`, a failed read session, or `RCC_RSR` missing from its output, means no write session: exit 3, last line "flash-boot-test: <why>: nothing written; check the link with probe, then run flash-boot-test ELF --write again". Its earlier lines say "nothing written" instead of "going on". `restore-app` and `restore-store` go on as before. Tests: `test_flash_boot_test_stops_after_a_failed_read_session` (stand-in, a failure at each of the three reads; two sessions only, flash unchanged), `test_flash_boot_test_stops_when_only_rsr_is_missing` (stubbed: session passes, `RCC_RSR` absent), `test_restore_store_runs_after_a_failed_read_session` (stand-in), with the existing `test_write_runs_after_a_failed_read_session` (restore-app) and `test_write_runs_when_rsr_unknown` (restore-store).
2. **The read-back message names the restore by sectors.** A new `restores(chunks)` gives the sectors and the restores, stores first; `next_after_failure` and the readback-differs line both use it. Tests: `test_readback_differs_names_the_restore_by_sectors` (sectors 1-5: `restore-app`; sector 10: `restore-store`; sectors 1 and 10: `restore-store --write then restore-app --write`). Stubbed, since the stand-in has no fault that corrupts a read-back.
3. **The stand-in prints "auto erase enabled"** just before each "wrote" line. The runner reads nothing from it; all tests pass with it in.
4. **Docs.** `docs/device-runs.md` (§ Rows, write rows' paragraph): the `flash-boot-test` stop, the read-back restores, and what the records show (the line just before each "wrote", only bank and padding notes before them, nothing marking when the erase begins) in place of "nothing before its erase". `docs/reports/runner-fixes.md`: a dated correction under items 4's note.
- Against the base runner (with this commit's tests and stand-in), 7 of the 8 new test cases failed; the one that passed is the restore-store case, whose behaviour this job keeps.

## Defaults I chose
- `RCC_RSR` missing stops `flash-boot-test` as well (runner-review § 2 asks for it; the brief names only the failed session).
- The stop line points to the `probe` row to check the link. No power-cycle line on this stop: like the `IWDG1RSTF` stop, nothing was written.

## Checks
- `pytest -q tools/swd` on `60fa96a`: 142 passed (runner-review's 134 plus 8).

## Next
- The coordinator merges `runner-fixes-2`; plan step 3 can then use `flash-boot-test` with the stop in place.
