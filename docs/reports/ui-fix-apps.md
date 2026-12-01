# ui-fix-apps: the apps grid, linked view, SET, Links and VSWR beside the mockup

Brief `docs/briefs/ui-fix-apps.md`. Code: fork `ui-fix-apps` 90b0feed (`pmr171_uiapps_glue.c`, `pmr171_mainview_glue.c/.h`); main repo: this report only. No `firmware/` change, no ARM image build, no device.

## Items
1. SET and Links scenes: they enter on base 830a6a8 already (panelsim `set.png` shows SET); the `cmp_*.png` looked at were from before ui-pictures' knob-then-press fix, as compare.py was not re-run. No scene change needed.
2. Linked view (90b0feed): mode at the strip's right; S and AF bars as vLinked (250 px from x 18, label at 314, redrawn on change); the key line (main's keys) for 5 s after it opens. S count and clock are now kept while the main view is hidden. Not done: the 53 px frequency (still 28B, about half the mockup's).
3. Apps grid (90b0feed): the key line for the first 5 s after opening, in its own rows 228-240 as the mockup's drawBar, under the description line. Not done: tile code 17 px semibold (still 11B). The page text: the mockup's vApps puts it right after "Apps", not beside the clock (brief and mockup differ; followed the mockup code, which matches ours).
4. Clock: our screens drew none, and `Pmr171MainView_Clock` dropped updates while hidden. Now the strip's clock is drawn at x 316 right-aligned, dim 11 px, while the RTC runs, and redrawn on change (Poll, 250 ms). The sim has no RTC, so its pictures show no clock: check on the radio.
5. VSWR: fixed by item 3's move: the key line no longer covers the slots line ("1 empty 2 empty ...").
6. SET: Region row shows "no region: TX refused" when TX range is Regional and region None (display only; `txpolicy.c` untouched).
7. SET differs only in data (brightness 5, sleep off, beep 10) and the stored-only " *" on Apps shown. Links: mockup's "Audio: 48 kHz..." line and LAN details missing (LAN not built); keys "▶ accept ◀ drop" against the mockup's "MENU accept . drop" (the link code's own keys, kept from ui-apps); the "In control" section's second line runs past the screen edge in both. Not changed: out of calls.
8. Pictures (`build/panelsim/cmp_*.png`, mockup shots copied from the ui-fix-modes worktree): still differs: linked frequency size; apps tile code size; linked key line drops "BAND bands" (the fit guard, 11B wider than the mockup's); no clock (sim); text and FT8 are ui-fix-modes'.

## Checks
panelsim `check.py` on fork 90b0feed: "host build 0 warnings, main build 0 new fork warnings and 0 in panelsim's own files, start-up 20 commands from the doc, 16/16 scenes pass". `make -s -C firmware check test` not run: `firmware/` unchanged.

## Next
- A font job: `make_font_tables.py` with a 17 px semibold table (full ASCII, about 6 KB) and a 53 px semibold one limited to ASCII 32-63 (digits, '.', ':', '?' for the fallback; about 14 KB; needs a per-font last-char in FONTS and the emitted `count`), then the tile code and linked frequency use them. The IBM Plex zip and freetype venv are not on this machine yet (network fetch).
- Linked key line: fit with the main view's `mv_keys_gap`/`mv_keys_fit` instead of the plain guard.
- Links: the Audio line, the section line that runs off the edge.
