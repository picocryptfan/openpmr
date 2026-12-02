# mode-screens report (jobs mode-screens to mode-screens-4)

Briefs `docs/briefs/mode-screens.md`, `-2.md`, `-3.md`, `-4.md`. Branch `mode-screens` in both repositories; last code commit fork 4e47b628, main docs 9369de8.

Cause: `P171_FONT_14` is 16 rows, ascent 13: strips with baseline 11 put the text's top at -2, so `text()` refused it; rows spaced 12 px overlapped; column counts came from a rounded 8 px advance where the real one is 8.375 px.

## Items

1. Lost-text check (fork 49cfd179, main 08fb81b, 424c696): `pmr171_text_lost` counts glyphs cut at the edge, refused prints, strip parts and key bar items left out; `check.py` fails a scene with any.
2. Start-up problem line (fork d75734f3): wraps at a space onto a second row, any row cut with an ellipsis.
3. Mode screens (fork 215d5a59, d75734f3): rows 16 px, strip 0-20, key bar 224-240, columns from real glyph widths; FT8/JS8 list panes 216 wide, right pane from 221; clocks in the strips (only while the RTC runs, so not in panelsim); JS8 frequency as MHz.kHz.
4. Apps screens (fork d75734f3): strip baseline 13; apps, set, links, vswr, linked lose nothing.
5. Key bar (fork 57ec5ef2, then 4e47b628): the gap between items goes 10 down to 4, then key to action 4 down to 2, else the widest spacing and the items that fit. FT8's bar fits at gap 4, key to action 2 (308 + 3 x 4 = 320 px): reads as four items in `ft8.png`; js8 and text bars at full spacing. "hold: apps" and `test_uimodes.c` lines 163, 166 unchanged.
6. JS8 rows (fork 57ec5ef2, main f0e0acc): decode rows end in "…" at the pane's edge; messages pane 4 rows, wrapped at word breaks by `um_wrap` (host test `test_wrap`, 7 checks; `test_uimodes` 116 checks, 0 failed).
7. JS8 selected row in full (fork 4e47b628): when the selected row is clipped, the bottom line shows its decoded text (not the dB and Hz columns, which the list shows) in bold, ending in "…" past 312 px; the hint returns when the selection fits; a TX line still takes precedence. The choice sits in `pmr171_js8_ui.c` `list()`, not host-testable code, so no host test.
8. Mockup (main 9369de8, docs): `vFt8`/`vJs8` now as the radio: 216 px panes, right pane at 221, strips with the clock and no sort, FT8 rows cut at the pane, JS8 rows ending in "…", messages wrapped by pixel width in 4 rows, the selected row in full on the bottom line; `drawBar` takes the same spacing rule.

## Checks (fork 4e47b628, main 9369de8)

- panelsim `check.py`: 25/25 scenes pass, 0 text lost (exit 0). `make -s -C firmware check test`: exit 0, every suite 0 failed (`test_uimodes` 116 checks).
- ARM `tools/build-uhsdr.sh firmware-pmr171-rx`: exit 0, errors 0, its summary counts warnings=37 (not compared with the last build's); eeprom and pins ok. `tools/check-pmr171-layout.sh`: exit 0, bank 1 786084 B used, 131420 B free.

Lost-text check caught: strip text refused at the top on every apps screen, decoded text and FT8/JS8 rows cut, the FT8 key bar's last item, the start-up's problem line past the edge, JS8 free text wider than its panes.
Still differs from the mockup: its FT8 bar items (pick, answer, CQ, slot) differ from the radio's (pick, slot, sort, hold: apps). No amber smear under "(none yet)" in the PNGs. Untested on the radio.

## Next

1. No panelsim scene selects a clipped JS8 row, so item 7's bottom line is not yet in a PNG: add a scene (the JS8 scene with the selection on row 2) or check it on the radio.
2. A JS8 text past 37 bold glyphs still ends in "…" on the bottom line; showing more needs a second line or scrolling, the coordinator's call.
3. Likely, not checked: a list redraw while a glue message shows on line 208 would replace that message with the full row (as the TX line change already can).
