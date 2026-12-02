# mode-screens report (jobs mode-screens and mode-screens-2)

Briefs `docs/briefs/mode-screens.md`, `mode-screens-2.md`. Branch `mode-screens` in both repositories. The second job stopped at its call budget with work left: see Next.

## Cause

`P171_FONT_14` is 16 rows, ascent 13: strips with baseline 11 put the text's top at -2, so `text()` refused it (apps screens too); rows spaced 12 px for the old text overlapped; column counts came from a rounded 8 px advance where the real one is 8.375 px.

## Items

1. Lost-text check (fork 49cfd179, main 08fb81b): `pmr171_text_lost` counts glyphs cut at the panel's edge, prints refused or cut, strip parts and key bar items left out; `check.py` fails a scene with any. Main 424c696: reset after the start-up, so each scene counts its own; the start-up screen is the startup and startfail scenes'.
2. Start-up's 7 (fork d75734f3): real. A 43-character problem line from `UiDriver_StartupScreen_LogIfProblem` ran past x 320 at 14 px (the cap was in characters). Problem lines now wrap at a space onto a second row; any row is also cut to its pixel width with an ellipsis.
3. Mode screens (fork 215d5a59, d75734f3): decoder rows 16 px, strip 0-20, key bar 224-240; text rows' columns from ten glyphs' width (37, not 38: the 2 lines cut); FT8 and JS8 list panes 216 wide (rows of 25 characters fit), divider at 216, right pane from 221; FT8 and JS8 strips show the clock again (only while the RTC runs, so not in panelsim), "sort" dropped from both, JS8's frequency as MHz.kHz.
4. Apps screens (fork d75734f3): strip baseline 13 in the 16 px strip; apps, set, links, vswr, linked now lose nothing.

## Checks

- panelsim `check.py` on fork d75734f3, main 424c696: 21/25 scenes pass. Fail: ft8 1 (key bar), js8, js8tx, js8auto 3 each (see Next). Was 14/25 with the reset alone, 3/25 before it.
- `make -s -C firmware check test` on the same commits: every suite reports 0 failed (exit status not captured).
- ARM build `tools/build-uhsdr.sh firmware-pmr171-rx` and `tools/check-pmr171-layout.sh`: not run (budget).

## What the lost-text check caught

Strip text refused at the top on every apps screen, decoded text and FT8/JS8 rows cut, the FT8 key bar's last item, the start-up's problem line past the edge, JS8 free text wider than its panes.

## Still differs from the mockup

Mockup `vFt8`/`vJs8` not yet moved to the 216 px panes, the clock and no "sort". No amber smear under "(none yet)" in the FT8 or JS8 PNGs. Untested on the radio.

## Next

1. FT8 key bar: "knob pick, A/B slot, sort, MENU hold: apps" needs about 325 px at 14 px. Shortening "hold: apps" changes `test_uimodes.c` lines 163 and 166 (they assert it): the coordinator's call.
2. JS8: list rows such as "-12 1480 Q2DEF: Q9YOU SNR -14" (29 characters, 243 px) and the messages pane ("HOW COPY? 73" in 97 px) are free text wider than the panes. Needs wrapping onto a second row (list selection then counts rows) or a full-width line for the selected message.
3. Move the mockup's `vFt8`/`vJs8` strips and panes to match item 3.
4. ARM build (`tools/build-uhsdr.sh firmware-pmr171-rx`, first compile of scan-fix's and modes-set's glue), then `tools/check-pmr171-layout.sh build/uhsdr/fw-i40h7-pmr171-rx.elf`.
