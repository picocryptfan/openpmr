# menu-out-fix-9: fix-8's three leftovers

Agent: pmr171-dev, Opus high (TX power). Call budget 25, hard: 3 for reading, 15 for the fixes and tests, 7 for the build and the report. Never guess (a hard rule since 8 Dec 2026). Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

Worktree `/home/user/Work/pmr171-wt/menu-out`, branch `menu-out` in both repositories (main 99145c06, fork 63204e35). Read `docs/reports/menu-out.md` "Fix 8" (its last paragraph names these three).

1. `RadioManagement_SetBandPowerFactor`'s in-band branch (`radio_management.c` about line 493) picks its /400 or /100 scale from `df.tune_old`; on the PMR-171 take it from the TX frequency (`RadioManagement_GetTXDialFrequency()`, as fix-8's between-band branch does). A `txpwr` case with RX and TX on opposite sides of 8 MHz and the two bias-reduce bits set differently, failing before.
2. The menuwalk fails when it's cut short (fewer entries walked than the table has); a negative.
3. The rows check reports a list entry for a flag bit no longer defined; a negative.

Every protection holds; store and defaults unchanged. No device, no `openocd`, no USB serial port, no key-up. Leave `STATUS.md`, `README.md`, `CHANGELOG.md` alone. Scratch under `$CLAUDE_JOB_DIR/tmp/mof9-*`. Every run through `tools/capped.sh`.

Checks, yours: `tools/build-uhsdr.sh firmware-pmr171` (rc 0, warnings at most 36, layout ok, legacy guard ok, bank 1 free stated; ELF to `/home/user/Work/pmr171-open-source/build/flash/menu-out-<fork hash>.elf`, checked to exist), `test_settings`, `test_menuwalk`, `test_uiapps` (from `firmware/`), panelsim `txpwr` and `main`, the rows check and its negatives. The coordinator runs the rest. Commit and push after each step. Report: a section "Fix 9" in `docs/reports/menu-out.md`, at most 8 lines. Hand back at most 3 lines. Written 8 Dec 2026 by the coordinator.
