# fmapp: the RADIO app, the stock's broadcast FM kept and improved

Agent: pmr171-dev, Opus high (the FM chip shares the soft I2C bus with the expanders that switch TX). Call budget 70, hard: 8 for reading, 42 for the build, 20 for the checks and the report. Run times on this busy machine: a build 3-6 min (builds queue on a lock), panelsim 15-25 min, `make -C firmware check test` 30-45 min. Run each long one detached with a summary file (as `/home/user/.claude/jobs/8d7d82b5/tmp/sv-chain/chain.sh` does) and wait in calls of at most 280 s; the waits count in the budget. Never hand back with a run going. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop. Never guess (a hard rule since 8 Dec 2026). Written 8 Dec 2026 21:35 UTC by the coordinator.

## Why

The owner, 8 Dec 2026: "Can you keep working on built in apps for now?" `docs/reports/apps-state.md` (on branch apps-state: `git show origin/apps-state:docs/reports/apps-state.md`) puts the broadcast FM tile next: the driver (`firmware/fmchip`) and glue (`pmr171_fm_glue.c`) exist, reached only by three Settings rows, with no tile and nothing saved. The stock's RADIO app: 88.0-108.0 MHz in 100 kHz steps, volume 0-15 in the chip, saves frequency and volume only (roadmap item 41, `docs/reports/broadcast-fm.md`, `fm-fixes.md`, `radio-trace.md`).

## Start

Worktree `/home/user/Work/pmr171-wt/fmapp`, branch `fmapp` in both repositories (main 297a417d, fork 09f524e1). Read by search and ranges. `broadcast-fm.md` item 4 says ids 513-522 were held out by a 511 limit; that limit is gone (`EEPROM_FIRST_UNUSED` is 675 on the PMR-171, `ui_configuration.h:729`): check which ids are free now and take new ones from 675 up. `acall` is adding its own tile beside you in `firmware/uiapps/uiapps.c`: add yours at the end of the table and keep the edit small, so the merge is easy.

## Build

1. **The tile**: RADIO on the Apps grid opens its screen: the station (MHz), signal strength if the chip gives it, volume, seek up and down, step up and down, stereo shown if the chip reports it. Improved: presets (keys 0-9 recall, a long press stores), saved station, volume and presets (settings rows in a Broadcast FM group; the web app shows them as other rows). RDS only if the chip on this board does it: the part isn't confirmed (a board photo names it); if not known, leave RDS out and say so.
2. **Audio and the rest of the radio**: as the stock where `radio-trace.md` or `broadcast-fm.md` say what it does (the main receiver's audio while FM plays, what a PTT press does, what leaving the app does); where not known, the safe choice: PTT or any TX request closes FM first and goes through every TX check as now, and leaving the app stops the chip.
3. **The bus**: every FM chip transfer and the expander writes that switch TX never interleave; a key-up never waits on an FM transfer longer than it does now. Say how the existing glue keeps this, or make it so, with a host test.
4. **Tests**: host tests for presets, saving, the TX hand-over and the bus rule; a panelsim screen of the app; each shown failing with its code taken out (say which edit).

TX Lock's default and the TX range's default stay exactly as they are; every TX check and protection holds.

## Leave alone

Calibration data, the EEPROM, `tools/swd/`, `firmware/txswitch/`, `firmware/eepromcal/`. Sectors 0, 14 and 15 and the serial EEPROM: never erased or written. No device, no `openocd`, no USB serial port, no key-up. Leave `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/` alone. Scratch under `$CLAUDE_JOB_DIR/tmp/fma-*`. Every run through `tools/capped.sh`.

## Checks

On your final code: `tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-rx` (rc 0, warnings at most 36, layout ok, pins ok, bank 1 free stated, floor 65,536 B; ELF to `/home/user/Work/pmr171-open-source/build/flash/fmapp-<fork hash>.elf`, checked to exist), panelsim, `node --test web/test/`, `make -s -C firmware check test FLASH_SRC=/nonexistent`: rc 0 with counts. Commit and push after each item, in both repositories where both change. Report `docs/reports/fmapp.md`, at most 30 lines: what was built with file:line, the stock's behaviour and its source, the ids taken, tests and whether each failed before, checks with counts, the ELF, Next. Hand back at most 4 lines.
