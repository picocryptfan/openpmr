# cat-cal-ram: CAT power calibration lasts until power-off

Branch `cat-cal-ram`, from master 9dbee000e. Brief: `cat-cal-ram` (22 Dec 2026), audit `cfg-write-audit` item 1.

## Change
- A5 CAT 0x56 (cal id 1) sets `ts.pwr_adj` for the band and level through `firmware/cat/cal_hold.c`. The live cell holds the host's value, so CAT reads and the TX power use it. The hold keeps the value the store had.
- `UiConfiguration_WriteConfigEntries` (autosave and the power-off save both call it) and `UiConfiguration_SettingsHash` see the stored value between `Pmr171Cat_CalSaveView(true)` and `(false)`. A CAT change alone starts no save; a save started by another change writes the stored value.
- A cell changed by another path since the host's write is let go at the next hash or save, and its own value saves as before. The power menu (`UiDriverMenuBandPowerAdjust`) lets its cell go at once (`Pmr171Cat_CalDrop`), which also covers the menu landing on the host's value.
- A settings load or "load defaults" lets each cell it sets go at once: `UiConfiguration_ReadConfigEntryData` calls `Pmr171Cat_CalDrop` after each UInt8 entry (no-op for a cell not held), so a load landing on the host's value saves what it set. Every `ts.pwr_adj` load or default goes through it (the config table's two rows are the only `pwr_adj` in `ui_configuration.c`; `ReadConfigEntries` is its only caller). A CAT write after the load holds again.
- Ids 2-10 (`pmr171_cal_ram`) were already RAM only (audit part 2 item 1) and are unchanged. Reads unchanged.
- No serial EEPROM or flash sector change. `cal_hold` knows no model or band plan; the glue sizes it with a static assert on `sizeof ts.pwr_adj`.

## Commits
- df3aba6a3: `cal_hold` and `test_calhold`. Before the wiring its 5 source checks failed (save, hash, glue set, old glue line, menu); the logic checks passed.
- 48cec5bb6: the wiring (glue, glue header, `ui_configuration.c`, `ui_menu.c`), the Makefiles. `test_calhold`: ok, 0 failed.
- baad6a3a1 (fix-326): `test_calhold` checks a load or "load defaults" landing on the host's value, and the wiring in `ReadConfigEntryData`; the wiring check failed before the fix (1 failed).
- 85dafa430 (fix-326): the fix (`ui_configuration.c`, a comment in `cal_hold.h`). `test_calhold`: ok, 0 failed.

## Tests on 85dafa430
All exit 0: `test_calhold`, `test_cat`, `test_settings`, `test_menuwalk`, `test_fmapp`, `test_txprotect`, `test_catfreq_glue`, `test_catptt_glue`. Full host suite and panelsim not run. Firmware build: queued in the coordinator's build queue, result not known at hand-back.

## Tests on 48cec5bb6
`test_calhold` ok. Also run, all exit 0: `test_cat`, `test_settings`, `test_menuwalk`, `test_fmapp`, `test_txprotect`, `test_catfreq_glue`, `test_catptt_glue`. Full host suite and panelsim not run (the merge-check queue runs them). Firmware build: queued in the coordinator's build queue, result not known at hand-back.

## Defaults and limits
- `CAL_HOLD_MAX` 40 cells (the table has 2 x 18 = 36). A write past it, or inside a save, is refused and the cell left as it was.
- Closed (fix-326, 85dafa430): a settings load or "load defaults" that set a held cell to exactly the host's value left the hold, so the save wrote the value stored before the CAT write. Only the boot-time calibration import writes the store directly, before any CAT frame.
- Not checked: that the firmware compiles; the build queue settles it.

## Device steps
None run (no radio in this job).

## Next
Coordinator: the build result for 85dafa430, then the merge check.
