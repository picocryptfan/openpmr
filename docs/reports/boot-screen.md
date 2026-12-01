# boot-screen report

Job: our own start-up screen, in the mockup and on the radio (`docs/briefs/boot-screen.md`). Running record; updated with each commit.

## Design

- Mockup view `vBoot` (buttons "Start-up" and "Start-up, a check failed"); the radio draws the same in `UiDriver_StartUpScreenInit` under `PMR171_BOARD` (`Pmr171_StartupScreen`), the other boards keep UHSDR's screen.
- Strip as on every screen: left the state ("Starting up" in amber, "Waiting 15 s: problems below" in red), right the model's name from a table keyed by the model id.
- The one mark: a single carrier drawn in 2 px bars in the waterfall's amber, beside "Open firmware" in P171 Mono 28 bold; version and fork commit below in 10.
- Five checks, a row each: temperature sensor, serial EEPROM (the calibration read), PA bias, flash store, panel; "ok" or a plain word in dim, a failure in red with a bar at the left (reads without colour) and the same 15 s hold. UHSDR's other problems and "firmware changed" get rows below.
- Last line: "based on UHSDR, GPLv3".

## Commits

## What still differs

## Next

Run panelsim `check.py`, the mockup shots and `compare.py`; look at both pictures.
