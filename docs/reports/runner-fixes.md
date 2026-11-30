# runner-fixes: write rows read apart, stop on a watchdog reset, name the next row

Brief: `docs/briefs/runner-fixes.md`. Base `eb5812e` (local `master`). Code `be0c084` and `f02ecab`, docs `d1a7f30` and `9d0cd1a`. No device calls, no fork changes. Written 30 Nov 2026 UTC.

## Items (all in `be0c084`; `tools/swd/run.py`, `test_run.py`, `standin_openocd.py`)
1. **Reads apart from writes.** `WRITE_READS` (`init`, `mdw 0x20000000 11`, `mdw 0x2001ff00 4`, `mdw 0x580244d0`, `shutdown`) runs first, 60 s cap, checked as an exact list (`check_ops("write-reads")`). A failed or timed-out session adds one line and the row goes on. `write_cmds` is the old list minus the two reads. Tests: `test_write_runs_after_a_failed_read_session`, `test_write_rows_read_refresh_then_program` (session 2 has no `md*`), the dry-run lists in `test_dry_run_write_rows` and `test_restore_store_and_full_image_rows` (old lists minus the reads, plus the read session's line).
2. **No write after a watchdog reset.** `IWDG1RSTF` set: no write session, exit 3, "power the radio off and on, then run <row> again". Clear: one line `RCC_RSR 0x...: IWDG1RSTF clear`. Not read: "unknown; going on". Tests: `test_write_rows_stop_after_a_watchdog_reset` (3 rows, flash unchanged, 2 sessions only), the clear line in `test_write_rows_read_refresh_then_program`, `test_write_runs_when_rsr_unknown`.
3. **`dtcm-reset` fourth word** `0x5AA5C33C` at `0x2001FF0C`, compared with the other three in both passes. The mark line now says what the word held before the test (WDG1 or not). Tests: `DTCM_W`, `test_dtcm_test_word_is_never_the_mark`, `test_dtcm_reset_reads_mark_word`. That last test's old assertion ("the verdict is still the three record words") was the old design, which item 3 replaces: it now asserts that a change to the fourth word sends the row to pass 2.
4. **Failure message** (`be0c084`, corrected in the next commit). `next_after_failure` counts openocd's "wrote N bytes from file" lines, the only ones the installed openocd prints for a write (the coordinator checked: it never prints "auto erase enabled", nor anything before an erase). With none, it says "no write confirmed; an erase of sectors <the row's sectors> may have begun". After n written parts, the sectors up to part n+1. It names `restore-store --write` for 10-13 and `restore-app --write` for 1-9, the stores first when both (the plan's order). A write-session timeout now keeps its partial output and gets the same message. Tests: `test_write_failure_names_the_next_row` (5 cases), `test_write_failure_across_both_regions`, plus the two existing `run restore-app --write` tests.
- `be0c084` also gave the stand-in openocd an "auto erase enabled" line, which the real openocd never prints. The correction takes it out.
- Correction, 30 Nov 2026: the real openocd does print "auto erase enabled", just before each "wrote" line in all four recorded write runs, so item 4's "never prints" and this line's "never prints" were wrong (the coordinator's mistake, found by `runner-review` § 6). Nothing in its output marks when an erase begins. `runner-fixes-2` puts the line back in the stand-in.
- I ran the new and changed tests against the base runner and stand-in: 18 of the 19 selected failed. I did not check which one passed.

## Defaults I chose
- The test word is `0x5AA5C33C`. The read session's cap is 60 s, and the write session's stays at 600 s.
- If the read session fails, `RCC_RSR` counts as unknown and the row goes on, as the brief says.
- `flash-boot-test`'s "again" line says `flash-boot-test ELF --write`.

## Checks
- `pytest -q tools/swd`: 134 passed on `9d0cd1a` (the correction's code is `f02ecab`).
- `make -C firmware check test`: not run again. The correction changes only `tools/swd`.
- `make -C firmware check test`: exit 0, every suite passed, on `d1a7f30`.

## Docs
- `docs/device-runs.md` (`d1a7f30`): the write rows' paragraph (two sessions, the `RCC_RSR` stop, the next-row line) and the `dtcm-reset` row (the fourth word; the mark word is now overwritten).
- `boot-review-2.md` § 4: the power-off after `iwdg-reset` is now also enforced in code, while the flag is set.

## What a device run would confirm
1. Step 1 of the next session: the read session's lines (heartbeat, DTCM, `RCC_RSR ... IWDG1RSTF clear`) before the write session.
2. That a write session's record shows a "wrote N bytes from file" line for each part written.
3. `dtcm-reset` pass 1 reads back `5aa5c33c` at `0x2001FF0C`.
4. After `iwdg-reset` pass 2, without a power-off, a write row refuses on `IWDG1RSTF`, and after a power-off it goes on.

## Next
Coordinator: merge `runner-fixes`.
