# ui-fix-apps: the apps grid, linked view, SET, Links and VSWR beside the mockup

Brief `docs/briefs/ui-fix-apps.md`. Code: fork `ui-fix-apps` 90b0feed (`pmr171_uiapps_glue.c`, `pmr171_mainview_glue.c/.h`); main repo: this report only. No `firmware/` change, no ARM image build, no device.

## Items
1. SET and Links scenes: they enter on base 830a6a8 already (panelsim `set.png` shows SET); the `cmp_*.png` looked at were from before ui-pictures' knob-then-press fix, as compare.py was not re-run. No scene change needed.
2. Linked view (90b0feed): mode at the strip's right; S and AF bars as vLinked (250 px from x 18, label at 314, redrawn on change); the key line (main's keys) for 5 s after it opens. S count and clock are now kept while the main view is hidden. Not done: the 53 px frequency (still 28B, about half the mockup's).
3. Apps grid (90b0feed): the key line for the first 5 s after opening, in its own rows 228-240 as the mockup's drawBar, under the description line. Not done: tile code 17 px semibold (still 11B). The page text: the mockup's vApps puts it right after "Apps", not beside the clock (brief and mockup differ; followed the mockup code, which matches ours).
4. Clock: our screens drew none, and `Pmr171MainView_Clock` dropped updates while hidden. Now the strip's clock is drawn at x 316 right-aligned, dim 11 px, while the RTC runs, and redrawn on change (Poll, 250 ms). The sim has no RTC, so its pictures show no clock: check on the radio.
5. VSWR: fixed by item 3's move: the key line no longer covers the slots line ("1 empty 2 empty ...").
6. SET: Region row shows "no region: TX refused" when TX range is Regional and region None (display only; `txpolicy.c` untouched).
7. SET and Links differences: see 11 and 13.
8. Pictures: see 13.

## Follow-up (budget 22)
9. Font tables (main dcb2943 generator, fork 3dc28e0a tables): `make_font_tables.py` gains P171_FONT_17B (17 px 600, full ASCII and symbols, +5,488 bytes of flash) and P171_FONT_53B (53 px 600, ASCII 32-63 only, so '?' stays the fallback, +12,841 bytes); the four older tables came out byte-identical. Total 39,755 of the 64 KB limit. Tile codes use 17B; the linked frequency uses 53B, or 28B when it doesn't fit (100 MHz and up, 11 characters).
10. Key line (3dc28e0a): the gap between pairs shrinks from 10 to 4 px before a pair is dropped, so the linked view keeps "BAND bands".
11. Links (3dc28e0a): USB gains "Audio: 48 kHz, 16-bit, both ways"; the bottom's second line is now "Only one can tune at a time; radio keys always work." (318 px, inside the screen). `text()` now cuts a string at the screen edge on the side it grows to, not at a fixed W - 4.
12. panelsim's font test (main 28084bd, 9865278) draws the two new tables; the 53 px one sits bottom left, clear of the scope test.
13. Pictures on fork 3dc28e0a: apps and linked now match the mockup's sizes. Still differs: SET data only (brightness, sleep, beep, the stored-only " *"); Links keys "▶ accept ◀ drop" (the link code's own keys) and LAN "not built"; the linked view's first note line ends at the screen edge in both; no clock in the sim.

## Checks
panelsim `check.py` on main 9865278 with fork 3dc28e0a: "host build 0 warnings, main build 0 new fork warnings and 0 in panelsim's own files, start-up 20 commands from the doc, 16/16 scenes pass" (the run before 28084bd failed `test`: the font test had no string for the new tables). `make -s -C firmware check test` not run: `firmware/` unchanged.

## Next
- The ARM image carries 18,329 new table bytes: check its flash headroom. On the radio: the strip clock on the apps screens, the linked S bar and AF values.
