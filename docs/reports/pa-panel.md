# pa-panel: the PA key's panel sets the real TX power step (10 Dec 2026)

Brief `docs/briefs/pa-panel.md`. Branch `pa-panel` in both repositories, based on usb-control (main 6e6cee47, fork 3929cc77).

## What changed
- Power panel (PA press): one row, "Power step" 1-25, default 5 (a fresh store's step), held at the ends, no wrap (`firmware/uikeys/uikeys.c`, new source `UK_SRC_PWR`). The glue loads it from `RadioManagement_PowerStepSet` when the panel opens and sets it with the new `RadioManagement_SetPowerStep` (fork `radio_management.c`), which the link's STATE_SET now calls too (`pmr171_oproto_glue.c`): one setter, held to 1-25, false and nothing changed when the board is not in steps. It sets `ts.power_level` through `RadioManagement_SetPowerLevel`, as the app's change did, so it is saved the same way. TX rules and protections untouched (no file under txswitch, txcarrier, txprotect changed).
- While the panel is open, `pwr_poll` redraws the row when the step changes elsewhere (the app, CAT). The main view's "PA L n" and the app's STATE read the same `ts.power_level`.
- Range: ours has no power range. CAT 0x2C's range (`pmr171_pwr_range`, RAM only) only scales the next CAT 0x28 and moves no power, so the row went. Drive: the drive is the stock's rule at the step (`Pmr171EepromCal_HfFactor`), no setting of its own, so the row went. Both in `development/hidden-settings.md` § 2.
- PA hold (`UK_A_PA_RANGE`): now nothing (keys plan says "H or L range"; with no range in ours there is nothing to switch). The enum value stays, unused.
- Commits: main 02461d11, fork 8fd2c6e3.

## Tests
- test_uikeys and test_uikeys_rxonly: 12,530 checks, 0 failed. Each fails with its line changed: source back to NONE (3 failed), range 1-20 (4), the hold back to PA_RANGE (2), default 8 (1). The setter, the stored step and the app's state are checked in panelsim, which runs the real glue and `radio_management.c`.
- Panelsim scene `papanel` (main f8879eb2, fork 8fd2c6e3): the link's setter puts step 7; PA press, knob +3: step in use 10 (what STATE reads) and the main view's "PA L 10"; then the app's step 12 shows in the open panel (`build/panelsim/papanel.png` seen: "Power step 12").

## Checks (main f8879eb2, fork 8fd2c6e3; later main commits are docs only)
- `firmware-pmr171` rc 0, 36 warnings, layout ok, pins ok, legacy ok, bank 1 80,132 B free (floor 65,536). ELF `/home/user/Work/pmr171-open-source/build/flash/pa-panel-8fd2c6e3.elf` (9,654,084 B).
- `firmware-pmr171-rx` rc 0, 36 warnings, layout ok, pins ok, legacy ok, bank 1 152,476 B free.
- Panelsim: 125/127 scenes pass, `papanel` among them, 0 host warnings, 0 new fork warnings. Known from the base usb-control (its two new settings rows, c2bb607e; being fixed there): `setbeacon`, `setkoch` fail, both again on a direct rerun. Also known from the base: `test_fmapp.c:114` (817 vs 818).
- `node --test web/test/`: 273/273 pass.
- `make -s -C firmware check test FLASH_SRC=/nonexistent` (fork 8fd2c6e3): rc 2, 35 suites 0 failed, then it stopped at the base's known `test_fmapp.c:114` (1 failed); the suites after it in the Makefile's order did not run in this command (test_uikeys and test_uikeys_rxonly ran on their own above, 0 failed).

## On the radio (10 Dec 2026, 02:59-03:01 UTC)
1. `tools/swd/run.py flash-boot-test pa-panel-8fd2c6e3.elf --write`: sectors 1-7 and 8-9 written and read back ok, core running (record `pmr171-re/swd/runs/20261210T025958Z-flash-boot-test.txt`). The radio stays on this build.
2. Over the link (HELLO, CONTROL, no PTT): STATE step 5; STATE_SET bit 5 step 8, answered STATE step 8; STATE again 8; put back to 5 (STATE 5). Evidence in the job folder, `pap-dev/row1-stepset.json`. No key presses, no key-up.

## Not done
- The panel change on the radio itself (needs a person at the keys): PA, turn the knob, check "PA L n" and the app.

## Next
- Once usb-control's fix for `test_fmapp.c:114` is merged in: `make -s -k -C firmware check test FLASH_SRC=/nonexistent` on this branch, so every suite runs.
