# mode-screens report

Brief: `docs/briefs/mode-screens.md`. Branch `mode-screens` in both repositories. Stopped at the call budget with work left: see Next.

## Cause

Confirmed: `P171_FONT_14` is 16 rows, ascent 13 (14B: 15, 12), so the strips' baseline 11 put the text's top at -2 and `text()` returned without drawing. The other rows were spaced 12 px for the old 10/11 px text; the key bar band was 228-240, 12 px for 16 px text.

## Items

1. Lost-text check, fork 49cfd179, main 08fb81b: `pmr171_text_lost` (`pmr171_font.c`) counts glyphs Print cuts at the panel's edge, prints the modes, JS8 and apps `text()` refuse or cut, strip parts left out and key bar items left out; `sim_main.c` writes it to each manifest, `check.py` fails a scene with any. Not yet: a separate "key bar drawn" area check. Before the fixes (`ms-check1.log`, not clean: two runs overlapped, see below) every scene from start-up on failed; the counter runs from boot, so each scene carries 7 from the start-up (startfail has the same 7; startup passes).
2. Decoder screen, fork 215d5a59: strip 0-20 baseline 14, frequency 20-50 (28B baseline 44, S label 44), waterfall band 50-90, stats 90-106, 7 rows of 16 px (tops 112-208; the last under a key's message, redrawn when it clears), key bar 224-240 with the mockup's gap rule. Mockup d3010e3 moved to the same rows.
3. FT8 and JS8, fork 215d5a59: strip 0-20, progress line 20-22 (the orange line at the top was this line, at 14-16 under an empty strip), header baseline 35, 10 list rows from 38, JS8 heard 5 rows, "To" at 131, 2 messages, bottom line 208-224, "Receive only: no heartbeat or replies" (was cut). Both strips drop the clock and "sort: ": with it the parts don't fit at 14 px. The QSO smear not yet confirmed gone.
4. Not done.
5. Dropped: parked by the owner.

## Checks

panelsim on fork 215d5a59, main 08fb81b (mockup commit d3010e3 is docs only): 3/25 scenes pass (boot, test, startup). Lost counts: main scenes and modes 7 (the start-up's 7 only); text 11 (15 before), ft8 11 (17), js8, js8tx, js8auto 9 (15, 16, -); apps 9, set 11, links 13, vswr 11, linked 10. So the mode screens still lose text 4, ft8 4, js8 2. Host tests and the ARM build not run. Item 1's check fails every scene until the start-up's 7 are found.

## Still differs from the mockup

The FT8 and JS8 strips have no clock in either now; untested on the radio. PNGs not looked at.

## Next

1. Find the start-up's 7 losses (startfail screen) and reset the counter as each scene starts, so a scene counts only its own (`sim_main.c`).
2. Find text's 4, ft8's 4, js8's 2 (print where `pmr171_text_lost` rises), fix, look at text/ft8/js8 PNGs for overlaps and the QSO smear.
3. Apps-glue scenes (apps 2, set 4, links 6, vswr 4, linked 3 above the 7): item 4.
4. `make -s -C firmware check test`, then `tools/build-uhsdr.sh firmware-pmr171-rx`.
Wait for merge checks with `pgrep -f '[m]erge-check.sh'`: the unbracketed pattern matched my own shell, and two of my panelsim runs overlapped before I stopped them (both stopped, checked with `ps -g`).
