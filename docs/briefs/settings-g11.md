# settings-g11: group 11 (System) and the action rows into the table; the check that every row of the design is in it

Agent: pmr171-dev, Opus high (code in the image). Call budget 45, hard: 6 for reading, 29 for the rows and their tests, 10 for the build and the report. Never guess (a hard rule since 8 Dec 2026): what you can't check, say is not known and what would settle it. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

Worktree `/home/user/Work/pmr171-wt/settings-g7-10`, branch `settings-g7-10` in both repositories (main bba17a3f, fork 1fd5230f). Read `docs/reports/settings-g7-10.md`, `docs/legacy-purge-next.md` §2 (the settings-move-11 line), `docs/settings-app.md` §1 group 11 and §3, then the code by ranges as settings-g7-10 did.

1. Group 11: System Info's lines as info rows (read only). GPS FIX, SAT TRACK and SAT LIST as info and action rows. Each UHSDR menu entry and handler case out in the same commit (a case another caller still uses stays; say which).
2. A host check that every row `docs/settings-app.md` §1 lists is in the table (by store id or, for keyless rows, by label), failing with a row taken out; and that no UHSDR menu entry is left whose setting the table has (a list of what's left for `menu-out`).
3. `web/settings.js`'s V1 aliases kept working; `test_menuwalk`'s pins moved to the table; a panelsim scene for the info rows and one action.

TX Lock's default and the TX range's default stay as they are; every protection holds. Bank 1 is 68,796 B free on the base (floor 65,536 B): say it after.

Other jobs run beside you: `js8-hb` (`firmware/js8/`), `store-v2`. Stay out of their files. No device, no `openocd`, no USB serial port, no key-up. Leave `STATUS.md`, `README.md`, `CHANGELOG.md` alone. Scratch under `$CLAUDE_JOB_DIR/tmp/sg11-*`. Every run through `tools/capped.sh`.

Checks, yours: `tools/build-uhsdr.sh firmware-pmr171` (rc 0, warnings at most 36, layout ok, bank 1 free stated; ELF to `/home/user/Work/pmr171-open-source/build/flash/settings-g7-10-<fork hash>.elf`, checked to exist), `test_settings`, `test_menuwalk`, `test_uiapps`, `node --test web/test/`, panelsim with only your scenes if you can (say how). The whole panelsim and `make check test` are run by the coordinator after you hand back. Commit and push after each step, in both repositories where both change. Report: a section "Group 11" in `docs/reports/settings-g7-10.md`, at most 15 lines, with the list of what's left for `menu-out`. Hand back at most 4 lines. Written 8 Dec 2026 by the coordinator.
