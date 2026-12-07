# tx-enable-3: the review's findings before the first key-up

Agent: pmr171-dev, Opus high (TX safety). Call budget 55, hard: 4 for reading, 24 for the fixes and their tests, 27 for the checks and the report. Run times: the firmware build about 2.5 min; `make -C firmware check test` about 20 min; `tools/panelsim/check.py` 10-20 min. Start the three as one detached chain right after your last code commit (as `$CLAUDE_JOB_DIR/tmp/lg-b/chain.sh` does, with a summary file) and wait in calls of at most 280 s; never hand back with a run going. Written 7 Dec 2026 17:04 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

Worktree `/home/user/Work/pmr171-wt/tx-enable-3`, branch `tx-enable-3` in both repositories, on `tx-enable-2` (main 77e89386, fork 11821965). Read `docs/reports/tx-review.md` (30 lines): fix its four findings as it suggests, each with a host test that fails before where one fits.

1. The `.` hold's carrier (`carrier()`, `pmr171_uikeys_glue.c:569`): a PTT press or any key ends it, it has its own 30 s limit whatever the TX timer says, and it refuses while a tuner tune or an SWR sweep runs (finding 4).
2. `RadioManagement_Tune(true)` refused: put `ts.power_level` back from `power_temp` (finding 2).
3. The panel's FT8 CQ and answer (finding 3): first a stop key (MENU or any key ends the run) and a CQ count limit (default 5 calls, a settings row if the FT8 settings have a place for it), then `link_up` true for the panel's own run (`run_port < 0`), so the panel keys up through the same path. The panel never says "Calling CQ" unless the run is keying.

The radio is running `tx-enable-2` with the calibration loaded and TX Lock off in its store, so these fixes go to the owner's first key-up: keep each one small.

Checks: the three above, plus the build's flash guard, layout, EEPROM and legacy checks; no new warnings (base 42, one of them fixed on `pmr171` already). ELF to `/home/user/Work/pmr171-open-source/build/flash/tx-enable-3-<fork hash>.elf`, checked to exist. No `openocd`, no radio, no USB serial port. Leave `STATUS.md`, `README.md`, `CHANGELOG.md`, `tools/swd/` alone. Scratch under `$CLAUDE_JOB_DIR/tmp/tx3-*`; every run through `tools/capped.sh`.

Report `docs/reports/tx-enable-3.md`, at most 20 lines: each fix with its lines, the tests and whether each failed before, the checks with counts, the ELF, what the owner should try at the first key-up, Next. Hand back at most 4 lines.
