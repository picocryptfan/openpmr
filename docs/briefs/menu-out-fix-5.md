# menu-out-fix-5: the last nine ROW_NEXT rows

Agent: pmr171-dev, Opus high (settings in the image). Call budget 40, hard: 4 for reading, 28 for the rows and their tests, 8 for the build and the report. Never guess (a hard rule since 8 Dec 2026): what you can't check, say is not known and what would settle it. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

Worktree `/home/user/Work/pmr171-wt/menu-out`, branch `menu-out` in both repositories (main 25e6619f, fork 5179ff48). Read `docs/reports/menu-out.md` "Fix 4" (its Next names the nine) and the rows check's ROW_NEXT list.

1. Each of the nine into the table as settings-g89 did the low-voltage bit fields (one row per bit field or half of a pair, each changing only its own bits), a choice row for the colour list, rows for the TX meter and the frequency font, the TX filter's value 0 as its own choice; range, default and help as UHSDR's menu had them; TX flag where it affects TX. A host test or panelsim check each, failing before (say the edit). ROW_NEXT ends empty (the TCXO onto NOT_READ only if nothing in this image reads it now; else a row).
2. In "Fix 4", replace "still running" for panelsim with the coordinator's result: the whole panelsim on main 74fd03a3 / fork 5179ff48 passed 106/106 (its log last written 09:58 UTC, 8 Dec 2026).

TX Lock's default and the TX range's default stay as they are; every protection holds. Store ids and the store format stay; saved values untouched. No device, no `openocd`, no USB serial port, no key-up. Leave `STATUS.md`, `README.md`, `CHANGELOG.md` alone. Scratch under `$CLAUDE_JOB_DIR/tmp/mof5-*`. Every run through `tools/capped.sh`.

Checks, yours: `tools/build-uhsdr.sh firmware-pmr171` (rc 0, warnings at most 36 from the build log's own count, layout ok, legacy guard ok, bank 1 free stated; ELF to `/home/user/Work/pmr171-open-source/build/flash/menu-out-<fork hash>.elf`, checked to exist), `test_settings`, `test_menuwalk`, `test_uiapps`, `node --test web/test/`, the rows check and its negative. The whole panelsim and `make check test` are run by the coordinator. Commit and push after each step. Report: a section "Fix 5" in `docs/reports/menu-out.md`, at most 10 lines. Hand back at most 4 lines. Written 8 Dec 2026 by the coordinator.
