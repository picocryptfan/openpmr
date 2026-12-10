# pa-panel: the radio's PA key sets the real TX power step

Agent: pmr171-dev, Opus high (code on the TX power setting). Call budget 70, hard: 10 for reading, 35 for the code and host tests, 15 for checks, 10 for the build, a device read and the report. Run times: a build 3-6 min, panelsim 15-25 min, `make -C firmware check test` 30-45 min; run each long one detached with a summary file and wait on it yourself in calls of at most 280 s; builds through `tools/build-uhsdr.sh` (it waits for the machine's build lock). Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026). Written 10 Dec 2026 by the coordinator.

## Why
The owner asked on 10 Dec 2026 where the power step setting is. In test.9 the PA key opens a "Power" panel (Power 1-20 W, Range, Drive %) whose values are stored only and reach no TX call (`firmware/uikeys/uikeys.c:83`); the real step (1-25, `docs/reports/power-steps.md`) is set only by the app's "Power step, 1-25" box, CAT 0x28 (`pmr171_cat_glue.c:491`), the link's STATE_SET (`pmr171_oproto_glue.c:403`) and a channel's stored step. A new setting starts at step 5, which gives almost nothing, so a tester using only the radio can't raise it. The main screen shows the step as "PA L n".

## Start
Worktree `/home/user/Work/pmr171-wt/pa-panel`, branch `pa-panel` in both repositories, based on `usb-control` (main 6e6cee47, fork 3929cc77; merge order: usb-control first). Read by search: `firmware/uikeys/` (panels, rows, targets, how a row reaches the radio through the fork's glue), `docs/reports/power-steps.md`, the power step functions in `radio_management.c`, the link's and CAT's step setters above, the main view's "PA L n", what the stock's PA key and power settings do (`docs/stock-firmware.md`, `docs/keys-plan.md` row PA).

## What to do
1. **The Power panel sets the real step**: its first row is "Power step" 1-25 (the knob moves it live, as the link's STATE_SET does, through the same setter, saved like the app's change); the "Range" row sets the power range the stock's CAT 0x2C sets, if ours has one (say what ours does with range today), else it goes; "Drive" goes unless it maps to something real (say what). Every TX rule and protection stays as it is: the watt limit, the SWR trip, the TX lock, the refusals. The main screen's "PA L n" and the app follow a change made on the radio; a change from the app shows in the panel.
2. **The PA key's hold** (`UK_A_PA_RANGE`): make it do what the keys plan says, or nothing, and say which.
3. **Tests**: host tests in `firmware/test` (the panel row's range 1-25, the setter called, the stored value, the app's state following), each failing with its line taken out; a panelsim scene of the panel.

## On the radio
Build `firmware-pmr171`, install with `tools/swd/run.py flash-boot-test <elf> --write` (the owner's standing OK to flash; never sectors 0, 14, 15 or the serial EEPROM; the store stays), and read the step over the link (STATE) after a change made by the link, to show the shared setter works: no key presses are possible from here, no key-up of any kind. Leave the radio on your build.

## Leave alone
`firmware/txswitch/`, `firmware/txcarrier/`, `firmware/txprotect/` (read only), the calibration code, `firmware/opctl/`, `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`. Scratch under `$CLAUDE_JOB_DIR/tmp/pap-*`.

## Checks and report
`tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-rx` (rc 0, warnings at most 36, layout, pins and legacy guard ok, bank 1 free stated, floor 65,536 B; ELF to `/home/user/Work/pmr171-open-source/build/flash/pa-panel-<fork hash>.elf`), panelsim, `node --test web/test/`, `make -s -C firmware check test FLASH_SRC=/nonexistent`: rc 0 with counts. Commit and push after each item, both repositories. Report `docs/reports/pa-panel.md`, at most 30 lines. Hand back at most 4 lines.
