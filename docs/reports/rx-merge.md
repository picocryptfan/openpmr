# rx-merge: panelsim's volt region on the rx-sound and ui-panels merge

Branch `rx-merge` in both repositories (main from 274215d, fork from d388ab53). 1 Dec 2026.

## Cause

rx-sound's loader (fork 3856ec60, `ui_configuration.c`): in panelsim's store, which reads nothing, a missing record now loads every default, and `UiReadSettingEEPROM_Filter(true)` sets SSB to the 3.2 kHz BPF. Before, SSB stayed on filter path 0 (300 Hz), so the sim's carrier at +2.4 kHz never reached the meter and every SSB scene read the same noise level; FM, on its own filter, read something else. With the 3.2 kHz filter the reading follows the signal: main S8 (carrier in the USB passband), lsb S4 (no carrier below the centre), strong S9+10 (carrier at 4 times), fm S8 (same carrier).

Evidence, panelsim on the merge: as merged 6/9; with only the `load_eeprom_defaults = true` line off 9/9; with only the filter loader held at `false` 9/9. Confidence high.

## Fix

The firmware is right (a blank store should give the 3.2 kHz BPF); the table was out of date. `tools/panelsim/check.py`: `DIFFER` no longer wants `volt` in fm, and a new `SIGNAL` table skips `volt` in lsb, fm and strong, where only the simulated signal's level changes it. The mockup's `vfoLine` shows `sLabel(S.lvl)` in every mode, FM included, so FM has no expected difference there. The battery scene still must change `volt` (the supply warning), so a broken warning is still caught. Commit: see below.

## Checks

Panelsim on the fix: 9/9.

Next: commit, push both branches, run `tools/job-checks.sh` once.
