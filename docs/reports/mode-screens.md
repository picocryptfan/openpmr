# mode-screens report (jobs mode-screens, mode-screens-2, mode-screens-3)

Briefs `docs/briefs/mode-screens.md`, `-2.md`, `-3.md`. Branch `mode-screens` in both repositories; last code commits fork 57ec5ef2, main f0e0acc.

## Cause

`P171_FONT_14` is 16 rows, ascent 13: strips with baseline 11 put the text's top at -2, so `text()` refused it (apps screens too); rows spaced 12 px for the old text overlapped; column counts came from a rounded 8 px advance where the real one is 8.375 px.

## Items

1. Lost-text check (fork 49cfd179, main 08fb81b, 424c696): `pmr171_text_lost` counts glyphs cut at the edge, refused prints, strip parts and key bar items left out; `check.py` fails a scene with any, each scene counting its own.
2. Start-up problem line (fork d75734f3): a 43-character line ran past x 320; problem lines wrap at a space onto a second row, any row cut to its pixel width with an ellipsis.
3. Mode screens (fork 215d5a59, d75734f3): decoder rows 16 px, strip 0-20, key bar 224-240; text columns from ten glyphs' width (37); FT8 and JS8 list panes 216 wide, right pane from 221; clocks back in the strips (only while the RTC runs, so not in panelsim); JS8's frequency as MHz.kHz.
4. Apps screens (fork d75734f3): strip baseline 13; apps, set, links, vswr, linked lose nothing.
5. FT8 key bar (fork 57ec5ef2): every word kept; the gap between items now goes from 10 down to 1 px (was 4). The bar is 316 + 3 x gap px, so 2 px (322) failed and 1 px fits. "hold: apps" and `test_uimodes.c` lines 163, 166 unchanged. Mockup's `drawBar` rule matched (main docs commit "Mockup: key bar gap down to 1 px").
6. JS8 free text (fork 57ec5ef2, main f0e0acc): decode rows keep SNR, offset and callsign and end in "…" at the pane's edge (drawn on purpose, not lost). Messages pane: 4 rows, sender then text wrapped at word breaks by the new `um_wrap` (a long word breaks at the edge); an older message shows whole or not at all; only the newest, past 3 rows, has its last row clipped with "…". Host test `test_wrap` in `test_uimodes` (7 checks: word break, spaces dropped, long word, empty, UTF-8, rows past max, one row); `test_uimodes` 116 checks, 0 failed.

## Checks (fork 57ec5ef2, main f0e0acc)

- panelsim `check.py`: 25/25 scenes pass, 0 text lost (exit 0).
- `make -s -C firmware check test`: exit 0, every suite 0 failed.
- ARM build `tools/build-uhsdr.sh firmware-pmr171-rx` (first compile of scan-fix's and modes-set's glue): exit 0, no error or warning lines, no fix needed; eeprom and pins checks ok.
- `tools/check-pmr171-layout.sh build/uhsdr/fw-i40h7-pmr171-rx.elf`: exit 0, bank 1 785796 B used, 131708 B free.

## What the lost-text check caught

Strip text refused at the top on every apps screen, decoded text and FT8/JS8 rows cut, the FT8 key bar's last item, the start-up's problem line past the edge, JS8 free text wider than its panes.

## Still differs from the mockup

`vFt8`/`vJs8` not yet moved to the 216 px panes, 16 px rows, clocks, the row clip and the message wrap (only the bar's gap rule matches). No amber smear under "(none yet)" in the PNGs. Untested on the radio.

## Next

1. Move the mockup's `vFt8` and `vJs8` to the radio's rows, strips (with the clock), the clip and the wrap (brief mode-screens-3 item 3), docs only: not done (budget).
2. The selected JS8 row's full text has no place: the messages pane shows the inbox, not the selection. Where to show it is the coordinator's call.
3. A 1 px gap between FT8 bar items is tight; if it reads badly on the radio, the brief's fallback is "hold apps" (9 px less, gap 4), changing `test_uimodes.c` lines 163 and 166.
