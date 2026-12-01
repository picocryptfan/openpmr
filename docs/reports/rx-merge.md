# rx-merge: panelsim's volt region on the rx-sound and ui-panels merge

Branch `rx-merge` in both repositories (main from 274215d, fork from d388ab53). 1 Dec 2026.

## Cause

rx-sound's loader (fork 3856ec60, `ui_configuration.c`): in panelsim's store, which reads nothing, a missing record now loads every default, and `UiReadSettingEEPROM_Filter(true)` sets SSB to the 3.2 kHz BPF. Before, SSB stayed on filter path 0 (300 Hz), so the sim's carrier at +2.4 kHz never reached the meter and every SSB scene read the same noise level; FM, on its own filter, read something else. With the 3.2 kHz filter the reading follows the signal: main S8 (carrier in the USB passband), lsb S4 (no carrier below the centre), strong S9+10 (carrier at 4 times), fm S8 (same carrier).

Evidence, panelsim on the merge: as merged 6/9; with only the `load_eeprom_defaults = true` line off 9/9; with only the filter loader held at `false` 9/9. Confidence high.

## Fix

The firmware is right (a blank store should give the 3.2 kHz BPF); the table was out of date. `tools/panelsim/check.py`: `DIFFER` no longer wants `volt` in fm, and a new `SIGNAL` table skips `volt` in lsb, fm and strong, where only the simulated signal's level changes it. The mockup's `vfoLine` shows `sLabel(S.lvl)` in every mode, FM included, so FM has no expected difference there. The battery scene still must change `volt` (the supply warning), so a broken warning is still caught. Commit 0504da6.

## Checks

Fix 0504da6 (main), fork unchanged at d388ab53. `tools/job-checks.sh` on d8937fb (fork d388ab53), still running at hand-back (pid 2662416, summary `build/job-checks.txt`, logs `build/jc-*.log`); the coordinator reads the rest:

    start 15:57Z d8937fb Report rx-merge: cause and fix
    firmware check test rc=0
    panelsim check rc=0
    swd tests rc=0 174 passed in 227.35s (0:03:47)
    build firmware-pmr171 rc=0 warnings=37 errors=0 (baseline 37)
    eeprom check negative test ok: fails on the upstream fw-i40h7.elf
    pins check negative test ok: fails on the upstream fw-i40h7.elf
    eeprom check tool test ok: a failing nm and an empty name set both fail check 2

Next: if the run was still going, read `build/job-checks.txt` for the builds' warnings against `tools/warnings-baseline`.
