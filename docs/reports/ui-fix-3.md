# ui-fix-3 (report)

Fork branch ui-fix-3: 4f365199 (items 1-5), c51fe780 (the zoom's force as uint8_t, after the coordinator's _Bool note). Here: a107187 (key lines and their test).

1. Small spectrum: UiSpectrum_Redraw no longer returns while Pmr171UiModes_Up(); it sets pmr171_data_only, and the draws alone (scope, frequency bar, waterfall blit) check SPECTRUM_DRAWS. New UiSpectrum_Pmr171Zoom draws the centre eighth of the newest 40 waterfall lines into 0-320 by 40-80, passband edges 1 px amber, only when a new line is in (Poll, 100 ms). Main screen: the only added work per frame is three reads of one bool (checked by reading the diff; no timing on the radio). The FT8 screen now runs the FFT too (as the brief says); the S-meter now updates under both screens. Lines drawn without the main view's per-line frequency offset.
2. Text strip: VFO, mode, filter width (mv_fmt_width, as the main view), "AFC off" (UHSDR has no AFC, so the mockup's "+0 Hz" would be made up), NR/NB, clock at the right; redrawn when one changes. S-label in 17 px bold: no 15 px font exists, 17B is the nearest. A key's message now goes on its own line (216-228, the mockup's send line); the key line always shows keys.
3. FT8: strip clock; keys "knob pick, A/B slot, ◀▶ sort, MENU hold apps" (answer and CQ left off; sort kept because it works). Text keys: "knob tune, ▲▼ scroll, MENU hold apps". test_uimodes checks updated to the new lines (no key this image can't do).
4. Linked view: first note line split after "full screen."; the rest joins "Hold MENU for the apps." on line 2.
5. Early boot screen: Pmr171_ModelName() in pmr171_rfpath_glue.h is now the one model table; the start-up view and pmr171_boot_screen.h both use it (boot screen: PMR171_RFPATH_MODEL_DEFAULT, as the settings aren't read yet).
6. Pictures (sim on ad671a5e, looked at myself): text shows the zoomed waterfall with two amber edges (CW 500), the strip "VFO A CW 500 AFC off", S1 larger, keys on the key line; FT8 and linked match the code above, the linked note now ends inside the screen; startup shows "PMR-171" from the table. compare.py could not run: no mockup_*.png exists here or in the main checkout (tools/mockup-shot.js not run).
Still differs: S-label 17 px against 15; "AFC off" against "AFC +0 Hz"; FT8 keys keep sort and MENU hold apps, no answer or CQ; no clock in the sim (no RTC); zoom lines without per-line frequency offset.

## Checks (fork ad671a5e, here a107187)
- Fork pmr171 (c3b6d0dc) merged into ui-fix-3: ad671a5e, no conflicts.
- panelsim check.py: 17/17 scenes pass, 0 new fork warnings. No hang: the first run was just slower than my 280 s cap.
- firmware make check test: pid 3493059, \$CLAUDE_JOB_DIR/tmp/uifix3-checks.log; finished; last line "test_aprs_glue: 4 checks, 0 failed", 0 lines naming a failure or error.
- ARM -fsyntax-only -Wall -Wextra: not completed; the board config headers stop it (#error OVI40 boards support only CORTEX_M7), none of the errors are in my code. build-uhsdr.sh's own check covers it.

## Next
Build the image; render the mockup pictures (tools/mockup-shot.js) and run compare.py.
