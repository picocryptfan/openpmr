# covers-3 report

Branch covers-3: main e792abd, fork 3b5488a6 (on main c3b138c, fork d5bf217c). Code commits 3b5488a6 (fork) and e792abd (mockup, check.py).

## Items
1. Key bar at 224-239 (fork 3b5488a6): uiapps' bar and its clear moved from 228-239 to 224-239 (uimodes' bar was already there); apps bottom line 208-223; SET help panel ends at 223; popups end above 224 (pop_y).
2. Links and linked lines (3b5488a6, e792abd): a 32-row strip at 192 with baselines 205 and 221, radio and mockup. Links sections at a 16-row pitch (title y+13, lines y+29/45/61), LAN section 48 rows. Mockup: LAN drops its third line ("Same controls as the laptop app.") and linked shows the last 5 decoded lines, not 6, so nothing above 192 is covered.
3. "Starting up": the start-up strip's text at row 0, not 1 (ui_driver.c). "B 14.003.000": the main view clears the VFO line whole when a popup opens (Pmr171MainView_Popup), so its left end beside the popup is blank; the mockup still shows it there.
4. vswr "1-4 empty" at 208-223 (baseline 221).
5. COVERED_FAILS = True (e792abd).

## Covers
Before 24 (covers report); after items 1-2: 5 ("1 empty" to "4 empty", "B 14.003.000"); after all: 0, with covers failing.

## Pictures
Links (panelsim) checked by eye: sections, strip at 192 and the bar fit with nothing cut but the strip's second line, "Only one can tune at a time; radio keys always work.", which runs past x 319 in F10 as before. Main, linked and FT8 not compared by eye (call budget); their PNGs are in build/panelsim.

## Checks (main e792abd, fork 3b5488a6)
- panelsim: 29/29 scenes pass, 0 new fork warnings, 0 covered text with COVERED_FAILS True.
- mockup-shot: every scene ok, no script error.
- ARM build firmware-pmr171-rx: rc 0, 0 errors; bank 1 125968 B free.
- make check test: make rc=124 

## Next
1. vswr marker for a VHF/UHF band (Next 4 of covers): not done, no 144 MHz scene; "marker 144.xxx.xxx" may start at x 172, where "no sweep run" ends.
2. Links strip's second line is too wide for the screen: shorten it ("One tunes at a time; radio keys work.") in both.
3. Compare main, linked and FT8 PNGs with the mockup's.
