# screen-fixes-1 report (5 Dec 2026, stopped at the call budget: checks not run)

Causes (from the code; confidence medium-high, not seen on a device):
- UHSDR's own decoder text line (`UiDriver_TextMsgClear`/`TextMsgDisplay`, Yellow at layout `TextMsgLine` 5,92), FreeDV's SNR/BER (`FreeDv_Display*`, 5,104 and 5,116) and the snap box and marker (`UiSpectrum_InitCwSnapDisplay`, Green box, Yellow marker at `SNAP_CARRIER` 27,122) draw at the old UHSDR layout's places, which on OpenPMR lie over the main view, the mode screens and the lists. Nothing checked whether one of ours was up, except FreeDV's SNR/BER (`!Pmr171UiModes_Up()`), which is false while the Modes list covers the screen: so it drew over the list.
- Leaving FreeDV runs `FreeDv_DisplayClear` (spaces on black at 5,92: the thin black bar); RTTY and PSK31 reprint the text line on each decoded character, over their text screen's info line.
- What is saved: the mode and `cw_decoder_config.snap_enable` (default on). In AM, SAM, CW and PSK31 the mode prepare draws the snap box, and the marker follows the carrier (the moving yellow dot), so a power cycle in AM brings it back. Fixed where it is read (the draw), store format unchanged.

Fixes (fork `pmr171-uhsdr` branch screen-fixes, 99df4960):
- `Pmr171UiModes_LegacyFree()` (pmr171_uimodes_glue.c): true only with no mode screen, menu, list, panel or OpenPMR main view up. The text line, FreeDV SNR/BER and labels, the snap box and its marker all draw only then; the text buffer still clears on mode change, and our screens keep getting the text through `Pmr171UiModes_Char`.
- Boot screen: `PMR171_BOOT_SCREEN_MS` 2000 in ui_driver.c, counted from when the screen is drawn (`UiDriver_StartUpScreenInit`), so start-up's own time counts and nothing waits longer than needed; was 0.4 s from the end of start-up. Warning 3 s and problem 6 s holds unchanged. The constant is not in pmr171_release.h because tools/release-version.sh writes that file.

Scenes (main repo 6bce9908): fdvlist (FreeDV, then MODE), fdvrtty, fdvpsk, fdvam (FreeDV, then that mode), each feeding text through `UiDriver_TextMsgPutChar`; check.py gained a `none` manifest line (colours that must not be in a box): no Yellow in 150x40 at TextMsgLine, no Yellow or Green in 64x60 at the snap box. Power cycle: not simulated (the sim has no restart). Before the fix (6bce9908, fork 4e1701e7): all four FAIL, 49/53 pass, 0 warnings: fdvrtty and fdvpsk a black draw at 5,92 over the info line, fdvam 99 Yellow/Green pixels in the snap box, fdvlist the S-meter text covered (the list itself, x 23-296) and the USB line covered at 5,92. After the fix (fork 99df4960): not finished at the budget; stopped (pid 3408437). If fdvlist still fails on the S-meter cover, that is the scene (the list over the main view), not the fix: look before changing code.

Checks: only the pre-fix panelsim run finished. Not run: panelsim after the fix, the three builds, layout check, `make check test` (no file it compiles changed).

Next: run panelsim on 6bce9908 + fork 99df4960; if a `none` box fails after the fix on a colour the screen draws on purpose (the Modes list or text screen using pure Yellow, or the main view pure Green), shrink that box rather than drop it. Then the three builds (warnings 37, 37, 38) and the layout check.

## screen-fixes-2 (5 Dec 2026, stopped at the call budget of 22)

- Panelsim on 03d0302a + fork 99df4960: fdvrtty, fdvpsk, fdvam ok; fdvlist FAIL only on 'S9+0' at 277,55 covered by the Modes list (x 23-296), the list itself, not decoder text; the USB line at 5,92 is clean now. The rest of that run was stopped to rerun.
- Scene fixed, not code (772f6195): fdvlist now restarts the covered-text check (REC_SCENE) just before MODE opens the list, since the list covers the main view on purpose; text drawn over the list after that still fails, and the none boxes are unchanged.
- Panelsim on 772f6195: not finished at the budget, stopped at 42 scenes run, 0 failing so far. fdvlist: fdvlist: 37750 commands, 5 boxes, ok -> build/panelsim/fdvlist.png.
- The first detached run lost its output (python buffered under capped.sh with setsid); later runs use python -u and write the log inside the unit.
- Not run (budget): the three builds (warnings 37, 37, 38), the layout check, make check test.
- Next: finish panelsim on 772f6195 if not done above, then build firmware-pmr171, firmware-pmr171-rx, both, one at a time, the layout check on each pmr171 ELF, and make -s -C firmware check test, all through the usual tools.
