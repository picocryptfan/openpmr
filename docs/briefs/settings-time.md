# settings-time: group 7's Time row, and the every-row check in make check

Agent: pmr171-dev, Opus high (code in the image). Call budget 30, hard. Never guess (a hard rule since 8 Dec 2026): what you can't check, say is not known and what would settle it.

Worktree `/home/user/Work/pmr171-wt/settings-g7-10`, branch `settings-g7-10` in both repositories (main e4bd80b6, fork 9edaa05d). Read `docs/reports/settings-g7-10.md` "Group 11", `docs/settings-app.md` §1 group 7's Time row, `tools/settings-rows-check.py`, and the RTC set entry and its handler in `ui_menu.c` by ranges.

1. The Time row (hour, minute, second; shown only when set by hand, as §1 says) into the table on the RTC's own set function, every side effect kept; its UHSDR menu entry and case out (a case another caller still uses stays; say which); a panelsim set check; a test failing with it removed.
2. `tools/settings-rows-check.py` run by `make check` (or the merge check, whichever runs the other repository-level checks; say which), passing, and its negative test failing with a row taken out.

TX Lock's default and the TX range's default stay as they are. Other jobs run beside you: `js8-hb`, `store-v2`. Stay out of their files. No device, no `openocd`. Leave `STATUS.md`, `README.md`, `CHANGELOG.md` alone. Scratch under `$CLAUDE_JOB_DIR/tmp/stm-*`. Every run through `tools/capped.sh`. Checks, yours: `tools/build-uhsdr.sh firmware-pmr171` (rc 0, warnings at most 36, layout ok, bank 1 free stated; ELF to `/home/user/Work/pmr171-open-source/build/flash/settings-g7-10-<fork hash>.elf`, checked to exist), `test_settings`, `test_menuwalk`, the rows check. The whole panelsim and `make check test` are run by the coordinator. Commit and push after each step. Report: a section "Time row" in `docs/reports/settings-g7-10.md`, at most 8 lines. Hand back at most 4 lines. Written 8 Dec 2026 by the coordinator.
