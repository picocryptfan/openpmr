# tx-vu-2: tx-review-6's findings before the release

Agent: pmr171-dev, Opus high (the TX path and the PA). Call budget 75, hard: 8 for reading, 35 for the fixes and tests, 32 for the checks and the report. Run times on this busy machine: a build 3-6 min, panelsim 15-25 min, `make -C firmware check test` 45-60 min. Run each long one detached (`setsid -w nohup ... & echo $!`) with a summary file and wait on its pid yourself in calls of at most 280 s (`timeout 280 tail --pid=PID -f /dev/null`); a `timeout` around `tools/capped.sh` doesn't stop its run. Start `make check test` early, as soon as the code is final, so it finishes inside the budget. Never end a turn or hand back with a run going. Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026). Written 9 Dec 2026 by the coordinator.

## What (worktree `/home/user/Work/pmr171-wt/tx-vu`, branch `tx-vu`, pull first)
Read `docs/reports/tx-review-6.md` whole and `docs/reports/tx-vu.md`.
1. **Must fix**: a CAT mode change while keyed is refused, as the link (`pmr171_oproto_glue.c:391`) and the mode keys do (`glue_set_mode`, `pmr171_cat_glue.c:221-239`). Host tests for the review's breaking inputs (USB then CWR keyed; AM then NFM keyed at 28.5 MHz; LSB then USB keyed at 7.299 MHz), each failing before the fix.
2. **Coupling factors**: a key-up on a frequency whose forward/reflected coupling factor is not the unit's own (the table stops at 60 MHz; 6 m's is UHSDR's default) is refused with its own reason, in the refusal list and the panel's words, unless the unit's store holds that band's factor (then use it). Say in the report which HF and 6 m bands key on this radio after this, from the store's ids, without any value.
3. **CAT FM**: on `tx-vu-e15ba728` (9 Dec 14:58 UTC, 7.165 MHz, the radio in USB), CAT 0x0A with (5, 5) and with (6, 6) left the mode at USB. Find why (`mode_from_cat`, `RadioManagement_IsApplicableDemodMode`); fix if it's a bug, with a test.
4. `make -s -C firmware check test FLASH_SRC=/nonexistent` run to the end on the final code: rc and counts.

TX Lock's default, the TX range's default, the power steps, the watt limit, the SWR trip and every protection stay as they are or get stricter.

## Leave alone
As in `docs/briefs/tx-vu.md`.

## Checks
As in `docs/briefs/tx-vu.md` § Checks, on the final code (ELF `tx-vu-2-<fork hash>.elf`). A § tx-vu-2 in `docs/reports/tx-vu.md`, at most 12 lines: per item file:line, tests and which failed before, the bands that key, checks with counts, the ELF. Hand back at most 4 lines.
