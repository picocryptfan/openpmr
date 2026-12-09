# chan-steps: channels store a power step 1-25, and the web's channel power is in steps

Agent: pmr171-dev, Opus high (stored user data: the channel records). Call budget 90, hard: 12 for reading, 50 for the change and its tests, 28 for the checks and the report. Run times on this busy machine: a build 3-6 min (builds queue on a lock), panelsim 15-25 min, `make -C firmware check test` 30-45 min. Run each long one detached with a summary file and wait on it yourself in calls of at most 280 s (`timeout 280 tail --pid=PID -f /dev/null`); the waits count in the budget. Never end a turn or hand back with a run going. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop. Never guess (a hard rule since 8 Dec 2026). Written 9 Dec 2026 by the coordinator, after 12:18 UTC.

## Why
The owner asked for power steps 1-25 everywhere, step 5 the default, step 25 the stock's full drive ("None of this fractional wattage"; power-steps-3). `docs/reports/power-steps.md` § Stored power and § Steps only: channels still store UHSDR's five levels, shown as steps 1, 2, 6, 25 (`chanui_power_step`, `firmware/chanui/chanui.c:163`), so a channel can't hold most steps; the web bulk edit still says "power W" (`web/index.html:360`) and the VFO panel "Power, W" (`web/index.html:209`) was not checked against steps.

## Start
Worktree `/home/user/Work/pmr171-wt/chan-steps`, branch `chan-steps` in both repositories (main 6a496cd7, fork bd6ced7d: the coordinator's local merge, being checked now). Read by search and ranges: `docs/reports/power-steps.md` (§ Stored power, § Steps only), the channel record and its store (`firmware/chanstore/`, `firmware/channel/channel_manager.h`, `docs/reports/channels-store.md`), `firmware/chanui/chanui.c` power paths, `pmr171_chanui_glue.c` recall and save, the link's channel messages (`docs/protocol.md`, `firmware/oproto/`), `web/app.js` and `web/channels.js` power paths.

## What to do
1. **Record**: a channel holds a power step 1-25 (0: "use the VFO's step", if the record already has such a meaning; say which). Existing records keep the drive they had: each old level maps to the step the power-steps jobs use for it, by a version mark or a spare field, never by guessing at old bytes. Records in sectors 12-13 are rewritten only through the store's own write path; sectors 0, 14 and 15 and the serial EEPROM are never touched. Say in the report how an old record reads after the change, and test it.
2. **Radio**: the channel programmer sets any step 1-25 (as the VFO does), recall applies the stored step, a save from the VFO stores its step. The fold-back and every TX protection stay as they are; recall never sets a step above what the TX range and watt limit allow (as the VFO's step path does now).
3. **Link and web**: channel power in steps over the link (a new field or version, following `docs/protocol.md`'s rules for changes, with the doc updated), the bulk edit's column "power step, 1-25", the channel view and the VFO panel's power in steps on a steps model. Other models (UHSDR's levels) keep their own names: keyed by the model table, as power-steps-3 did.
4. **Tests**: host tests for the record (old record in, step out; every step round-trips; 0 and 26 refused or held as the code says), recall and save, the link field, `node --test` for the bulk edit and views. Show three failing with their edit taken out (say which).

TX lock, the TX range, the watt limit, the fold-back and every protection stay as they are.

## Leave alone
Calibration data, the EEPROM, `tools/swd/`, `firmware/dmr/`, `firmware/dmrboot/`. No device, no `openocd`, no USB serial port, no key-up. Leave `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/` alone. Scratch under `$CLAUDE_JOB_DIR/tmp/chs-*`. Every run through `tools/capped.sh`.

## Checks
On your final code: `tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-rx` (rc 0, warnings at most 38, layout ok, pins ok, legacy guard ok, bank 1 free stated, floor 65,536 B; ELF to `/home/user/Work/pmr171-open-source/build/flash/chan-steps-<fork hash>.elf`, checked to exist), panelsim, `node --test web/test/`, `make -s -C firmware check test FLASH_SRC=/nonexistent`, `tools/settings-rows-check.py` if a row changes: rc 0 with counts. Commit and push after each item, in both repositories where both change. Report `docs/reports/chan-steps.md`, at most 25 lines: the record change and how old records read, the link change, tests and which failed with their edit out, checks with counts, the ELF, what's left. Hand back at most 4 lines.
