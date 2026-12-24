# sb-rtty: RTTY's default sideband, and the DIGI side toggle (22 Dec 2026)

Code: commit 6d7589b7d on branch `sb-rtty`. No radio, no key-up.

## Done
- RTTY starts on LSB from 1.8 to 30 MHz (160 m to 10 m) and on USB above, until the user picks a side. The rule is its own row in a new per-mode table in `firmware/uikeys/uikeys.c` (`uk_sb_lsb_rows`, read by `uk_sb_start` and `uk_sb_banded`). PSK, plain DIGI and FreeDV still start on USB. No store field was added: each mode already has its own `sb_mem` entry; only `ts.digi_lsb` is shared.
- The start side that depends on the band is not a pick (`sb_auto` in `pmr171_modekey_glue.c` `sb_start`), so RTTY gets the next band's side until the user picks one. Once picked, the pick holds on every band (`sb_mem` is per mode, not per band and mode).
- `radio_management.c:2474` (the brief's 2628: the code has moved), the DIGI case of `RadioManagement_NextAlternativeDemodMode`, runs on the PMR-171: the SIDEBAND action (`ui_driver.c:8788`, channel mode's MODE held, `pmr171_uikeys_glue.c:122`). The PMR-171 build now calls `Pmr171ModeKey_DigiFlip`, which flips and notes the pick at once. Before, the flip was noted only at the next `Pmr171ModeKey_Now`, and a band change or A/B swap before that dropped it.
- `ui_driver.c:823` (`UiDriver_ToggleDigitalMode`) does not run on the PMR-171. Its only caller is `UiAction_ChangeDigitalMode` (`ui_driver.c:7261`), and that is called only from the touch regions (`ui_lcd_layouts.c:204`). Those are dispatched by `UiDriver_HandleTouchScreen` (`ui_driver.c:7844`), inside `#ifndef PMR171_BOARD` (7799-7901). Left unchanged.

## Tests (on 6d7589b7d)
- test_uikeys: 11132 checks, 0 failed. test_modeset_glue: ok. test_modekey_glue: ok.
- Failing before the fix: the new checks did not build (`uk_sb_start` was missing), and test_modeset_glue had 5 failures.
- test_modeset_glue now runs UHSDR's real `RadioManagement_NextAlternativeDemodMode`, with stubs for its SAM and FM cases.
- test_cwside and test_cwside_other: the Makefile has no targets by these names, so they were not run.

## Old expectations changed (please review)
Each one encoded "RTTY starts on USB" or "a start side is a pick":
- test_modeset_glue: the 7.085 MHz RTTY start is now LSB, followed by a user USB pick. "RTTY on LSB, the user's pick" is now reached with USB and then LSB, because LSB picked while already on LSB leaves RTTY for plain LSB (`uk_sb_flip`).
- test_modekey_glue:54 and 117: the 7 MHz start is LSB, and 117's first start moved to 6 m.
- test_modekey_glue:208: `sb_mem[RTTY]` is 0, not 1, because the start side at line 196 is no longer noted as a pick.

## Defaults chosen
- The HF range is 1.8 to 30 MHz. It is the same for every model, so the table has no model key.
- The test that stands in for "no frequency" (0 Hz) gives USB.

## Next
Firmware build queued (`fw tuner-write-retry`). The draft PR names no issue, because the brief named none.
