# ui-fix-3 (report)

Fork branch ui-fix-3: 4f365199 (items 1-5), c51fe780 (the zoom's force as uint8_t, after the coordinator's _Bool note). Here: a107187 (key lines and their test).

1. Small spectrum: UiSpectrum_Redraw no longer returns while Pmr171UiModes_Up(); it sets pmr171_data_only, and the draws alone (scope, frequency bar, waterfall blit) check SPECTRUM_DRAWS. New UiSpectrum_Pmr171Zoom draws the centre eighth of the newest 40 waterfall lines into 0-320 by 40-80, passband edges 1 px amber, only when a new line is in (Poll, 100 ms). Main screen: the only added work per frame is three reads of one bool (checked by reading the diff; no timing on the radio). The FT8 screen now runs the FFT too (as the brief says); the S-meter now updates under both screens. Lines drawn without the main view's per-line frequency offset.
2. Text strip: VFO, mode, filter width (mv_fmt_width, as the main view), "AFC off" (UHSDR has no AFC, so the mockup's "+0 Hz" would be made up), NR/NB, clock at the right; redrawn when one changes. S-label in 17 px bold: no 15 px font exists, 17B is the nearest. A key's message now goes on its own line (216-228, the mockup's send line); the key line always shows keys.
3. FT8: strip clock; keys "knob pick, A/B slot, ◀▶ sort, MENU hold apps" (answer and CQ left off; sort kept because it works). Text keys: "knob tune, ▲▼ scroll, MENU hold apps". test_uimodes checks updated to the new lines (no key this image can't do).
4. Linked view: first note line split after "full screen."; the rest joins "Hold MENU for the apps." on line 2.
5. Early boot screen: Pmr171_ModelName() in pmr171_rfpath_glue.h is now the one model table; the start-up view and pmr171_boot_screen.h both use it (boot screen: PMR171_RFPATH_MODEL_DEFAULT, as the settings aren't read yet).
6. Not done: see Checks.

## Checks (not complete)
- panelsim check.py: run on the tree before c51fe780, cut off by my 280 s timeout with no output: no result. Unknown whether it hangs or is just slow.
- firmware make check test: started detached, pid 3493059, log $CLAUDE_JOB_DIR/tmp/uifix3-checks.log; t9 passed, still running at hand-back.
- arm-none-eabi-gcc -fsyntax-only: not run. Merge of fork pmr171 (c3b6d0dc): git merge reported nothing and HEAD stayed c51fe780; not confirmed.

## Next
Run check.py detached with no timeout cap and read its result; if it hangs, look first at UiSpectrum_Pmr171Zoom and the Redraw change in the sim. Then compare.py; look at the text, FT8, linked and startup pictures; the -fsyntax-only check; confirm the fork branch contains c3b6d0dc.
