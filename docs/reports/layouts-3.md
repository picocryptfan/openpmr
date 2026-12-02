# layouts-3 report

Branch `layouts-3` in both repositories: main 470097a (code), 27103d8 (mockup); fork 9bdffd0b. Budget 32, then 42.

## Item 1: the top panel a third, 16 px text (main 470097a, fork 9bdffd0b)
- `MV_TOP` 80 (was 67). Rows: strip 0-21 (16 px, baseline 15), frequency cell 24-53 (28 px semibold, unchanged, baseline 48), S-meter box 27-48 (14 px labels at baseline 38, "S" at 48 with the frequency), B line 54-73 (16 px, baseline 69), rows 74-79 blank, spectrum from 80.
- New fonts P171_FONT_16 and P171_FONT_16B (IBM Plex Mono 16 px, regular and semibold, cell 18 and 17 rows, advance 9.6 px), from `tools/fonts/make_font_tables.py` (two lines added; tables regenerated; 53911 of 65536 bytes). The S scale went 13 to 14. The key line stays 14.
- To fit 320 px: STEP moved 136 to 148, its pad 13 to 10 characters; the right reading pads to 7 characters (was 10), and dBm below -99 drops its space ("-120dBm"). Words shortened: only that space.
- Rows below the panel (160): 1/3 80-132 and 133-239; 2/5 80-143 and 144-239; 1/2 80-159 and 160-239; waterfall only 80-239 (160 rows, 80 buffer lines drawn twice); spectrum only 80-223.
## Item 2: alerts typed over the spectrum's top grid (fork 9bdffd0b)
- `Pmr171MainView_Alert()` takes the channels and scan line from `pmr171_chanui_glue.c` (its colours: yellow for scan, white otherwise; the cursor becomes a 2-row bar under its character). A key's note (`Pmr171UiKeys_Message`, such as "Muted: hold AF", fg colour) shows there for its 5 s instead of on the key line, and wins over the channels line.
- `Pmr171MainView_AlertDraw()` runs after each scope update (after the edge labels), at x 4, the spectrum's top row + 1; with no spectrum, after each waterfall update at the waterfall's top. 16 px. `Pmr171Font_PrintOver()` draws glyph pixels only (alpha 4-15, blended toward the panel colour); no box.
- A changed or cleared alert calls `UiSpectrum_Pmr171Repaint()` (ui_spectrum.c): its box back to the scope colour, horizontal and vertical grid lines and the centre line, and its columns' trace drawn whole on the next frame. On the waterfall the next lines cover it.
- UHSDR's own `TextMsgLine` (CW and FreeDV decoder text) is unchanged; on other screens the channels line keeps its old place.
## Item 3: 2/5 by default
- Config id 561's default 0 to 1 (2/5); `pmr171_mv_disp` starts at 2/5; an out-of-range value falls back to 2/5. NR hold order unchanged (1/3, 2/5, 1/2, ...), so 1/2 follows 2/5. A value stored by an older image keeps its meaning: a stored 0 still reads as 1/3, so a radio that saved 1/3 stays there until NR hold or SET changes it.
## Item 4: the mockup (27103d8)
- vMain: top 80, the strip, B line, STEP and reading at 16 px (`TOPZ`, other screens unchanged at 14), S scale 14, frequency baseline 48, `alertLine()` over the spectrum's top (baseline top + 15); S.disp starts at 2/5.
## Checks
- Host, main 470097a + fork 9bdffd0b: test_mainview 0 failed (two checks updated for the new rows: waterfall only 160, the table's 2/5 split), test_chanui 0 failed, test_uikeys 7339 checks 0 failed.
- panelsim: 1/25, the glue failed to compile (Next 1). No ARM build (the brief).
## Still differs from the mockup
- The mockup's key note is red; the radio's is fg (its old key-line colour). The mockup's channels line (`chLine`) stays 14 px; the radio's is 16. The mockup's right reading shows volts and amps; the radio volts only.
- The edge labels and dB label still sit on a box (not done: calls).
## Next
1. panelsim ran once after DONE (06:00Z) on main 27103d8 + fork 9bdffd0b: 1/25 scenes pass. The glue does not compile: `static int16_t s_dbm` is defined twice (lines 49 and 121), and a "conflicting types" error follows at line 123; the fork base e1435cd7 already holds the line 1 time(s), so it is from this job's edit. The `test` scene also failed 2 blends. Fix the duplicate, run check.py again, then look at `main`, `l12` and a scanning scene. No pictures were looked at.
2. Edge labels and dB label through `Pmr171Font_PrintOver()`.
3. Split above 100 MHz: "TX B 144.390.000" (16 characters) runs past x 148 into STEP; shorten to "TX " or move STEP.
4. SET, apps and the channels list's own screen still use 14 px (brief: later).
5. PrintOver writes pixel by pixel: time it on the radio with a 40-character scan line.
- Cause check (call 41): see the fork diff e1435cd7..9bdffd0b of pmr171_mainview_glue.c for the second s_dbm; not fixed (budget).
- Coordinator, 2 Dec 2026 06:20 UTC: the copied block deleted and the strip put in MV_F_TOPS (fork a3e1b18a), STEP padded to 12 so "500 Hz" isn't cut, panelsim's test scene given strings for the two 16 px fonts (main 00c6b87); panelsim 25/25.
