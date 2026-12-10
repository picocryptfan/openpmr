# dead-settings-2: no jump in handset volume, the font and apps rows, PTT on RTS's TX rules, the radio check

Agent: pmr171-dev, Opus high (settings code, one device row). Call budget 45, hard: 6 for reading, 18 for the code and host tests, 10 for panelsim and the device row, 11 for checks and the report. Run times on this busy machine: a build 3-6 min, `make -C firmware check test` 30-45 min, panelsim about 20 min; run each long one detached with a summary file and wait on it yourself in calls of at most 280 s. Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026). Written 10 Dec 2026 by the coordinator.

## Why
`docs/reports/dead-settings.md` (read it whole). Four things are left: a radio whose store holds the old handset default 73 would get the handset 9 dB louder at the top step after an update (a handset is held at the ear); the Frequency font and Apps shown rows; the TX lock, the watt limit and the SWR trip are not host-tested on the PTT on RTS path; panelsim and the radio check were not run.

## Start
Same worktree and branch: `/home/user/Work/pmr171-wt/dead-settings`, `dead-settings` in both repositories. Read by search: how the store loads an older layout (its version and any migration), `spkvol_map_hvol`, rows 406 and 551 and what the stock's two settings do (`docs/stock-firmware.md`, by search), the RTS rule and the TX refusal chain's host tests.

## What to do
1. **Handset**: no radio's handset gets louder from this update. The stored 73 never drove anything before this branch, so it holds no choice of the user's: an older store's handset value becomes the new default once, by the store's own version or migration path (no write to flash sectors 0, 14 or 15 or the serial EEPROM). Host test: an older store holding 73 loads as 64; a new store holding 73 stays 73; each fails with its line taken out.
2. **Frequency font and Apps shown**: the owner's aim is to emulate the stock's features and improve them. Make each work as the stock's does if the cost is small: Apps shown's "used ones first" by a use count (say where it's kept and why), the font by the fonts already in the image that fit the frequency digits (no new font data). If one can't be done that way, remove its row and list it with the reason in `development/hidden-settings.md`. Say which, with the flash cost.
3. **PTT on RTS**: host tests that the TX lock, the watt limit and the SWR trip hold on the RTS path, each failing with its check taken out. No key-up.
4. **Checks and the radio**: run the checks below. Then, if the radio is free (no `openocd`, `fuser /dev/ttyACM0` empty; else wait up to 15 minutes and report not run), install with `tools/swd/run.py flash-boot-test <elf> --write` (never sectors 0, 14, 15 or the serial EEPROM; the store stays) and read settings 359, 488, 489, 409 and the two rows of item 2 back over the link. Receive only, no key-up of any kind, PTT on RTS left off. Leave "USB control" on Allow and the store valid.

## Known failures from the base
`firmware/test/test_fmapp.c:114` (817, now 818: your rows may move it again) and panelsim `setbeacon`, `setkoch` come from `usb-control`, which another job is fixing. Run `make -k`, list them as known, and fix only what this branch causes; don't merge other branches in.

## Leave alone
TX code, `firmware/txswitch/`, `firmware/txcarrier/`, the calibration code, `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`. Scratch under `$CLAUDE_JOB_DIR/tmp/dset2-*`.

## Checks and report
On your final code: `tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-rx` (rc 0, warnings at most 36, guards ok, bank 1 free stated), panelsim, `node --test web/test/`, `make -k -s -C firmware check test FLASH_SRC=/nonexistent`: counts, failures by name. Commit and push after each item, in both repositories where both change. Add `## dead-settings-2` to `docs/reports/dead-settings.md`, at most 20 lines. Hand back at most 4 lines.
