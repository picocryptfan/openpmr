# boot-screen report

Brief: `docs/briefs/boot-screen.md`. Main repo `boot-screen`, fork `boot-screen`, both pushed.

## Design
- Mockup view `vBoot`, buttons "Start-up" and "Start-up, a check failed". On the radio, `Pmr171_StartupScreen` in `UiDriver_StartUpScreenInit` under `PMR171_BOARD`, in P171 Mono and the mockup's colours; other boards keep UHSDR's screen.
- Strip: left the state ("Starting up" amber, or "Waiting 15 s: problems below" red), right the model's name from `su_models`, keyed by `pmr171_rfpath_model` (unset gives the build's default; an unknown id shows "model N").
- The one mark: a single carrier in 2 px amber bars beside "Open firmware" (28 bold). Below: version and fork commit (10), a hairline, five check rows, "based on UHSDR, GPLv3".
- Rows: temperature sensor, serial EEPROM, PA bias, flash store, panel. "ok" or a plain word in dim; a failure in red with a bar at the left (reads without colour) and UHSDR's 15 s hold. UHSDR's other problems and "firmware changed" add rows below; long lines are cut with "…".
- Defaults I chose: the EEPROM row shows the calibration read (`pmr171_eepromcal_result`), since UHSDR's config-EEPROM probe always finds none on the PMR-171 (that old grey "no EEPROM" note is now a comment). Hold times unchanged: 3 s, 15 s on a failure.
- Fork commit: the Makefile passes `PMR171_FORK_COMMIT` from `git rev-parse --short=8 HEAD`. With no git, the part is left out. Make doesn't track flags, so only a clean build updates it.

## Commits
- Fork: 02ddbeab (the view, the Makefile define), 3d74bee7 (long lines cut, row cleared first), 79c71c21 (a line break drawn as a space).
- Main: 16d59c3 (mockup view; panelsim `startfail` scene, mockup-shot and compare entries), 63e77d5, b04668f, 39804a5 (`startup` scene with every check passing: oscillator present, translate 6 kHz, PA bias 96; `startfail` keeps the host's two failures).

## Checks (main 39804a5, fork 79c71c21)
- panelsim `check.py`: 17/17 scenes pass, 0 new fork warnings.
- ARM `-fsyntax-only -Wall -Wextra` on `ui_driver.c`: not completed. It stops at `src/uhsdr_version.h`, which the build generates. Your ARM build gives the real result.

## What still differs (looked at both pictures)
- Version: the sim's stub prints nothing after "version"; the mockup shows a demo "2.17.3". I haven't seen the radio's version string.
- The sim shows a "firmware changed" row, because its saved version is 0. The radio shows it once after each new image.
- `startfail`: the sim has two red rows (Freq. Translation, cut; Local Oscillator), and PA bias says "not checked". The mockup has one red row.
- Glyphs: canvas IBM Plex Mono against P171 Mono. Positions match to about a pixel.
- Not changed: UHSDR's problem texts ("NOT Detected!"), and the early boot screen `pmr171_boot_screen.h`, which still hard-codes "PMR-171".

## Next
Build an image with `tools/build-uhsdr.sh`, which also checks `-Wall -Wextra` on the changed fork code. Then flash it, only with your OK, and look at the radio.
