# covers report

Briefs `docs/briefs/covers.md` and `covers-2.md`. Branch `covers` in both repositories; fork at a41f8b54.

## Items

1. Start-up rows (fork 7a2a2af0): row clears 16 px; extra lines end above 224. Checked: "firmware changed" gone from startfail.png, the warning lines end above the GPLv3 line.
2. Step text and S label (fork 7a2a2af0, a41f8b54): step unpadded at 148 in its own box. The S label's old box is now cleared whole before a value of another width is printed (7a2a2af0 cleared only the leftover, so "S9+10"/"S9+0" stayed listed). main.png against the mockup's main scene: S label right of the VFO line, "STEP 500 Hz" in place.
3. The rest (fork a41f8b54): vswr head baselines 29/42 (off the strip's row 15), "best SWR"/"no sweep run" at x 72, the marker line clears its own old box from x 173 on (never under "no sweep run"), the no-sweep message at baseline 134 (between the 3 and 2 labels); apps tile digit at y+15, inside the tile's fill; linked bars from x 24, 244 px (the "AF" label's box ended at 22), each value's old box cleared whole at the font's rows.
4. js8sel.png: the selection is on "Q4JKL: Q5MNO SN…" with "Q4JKL: Q5MNO SNR -07" on the bottom line. No turn count change.
5. `COVERED_FAILS` left False: 24 covers remain (Next).

## Covers

Before 43 distinct (set-fix); after 7a2a2af0 33 (step, start-up, S-label-step gone); after a41f8b54 24 (S label, vswr head/strip/"3"/marker, tile "1", linked "AF", "S9", "24" gone).

## Checks (fork a41f8b54)

Panelsim 29/29 scenes, 0 new fork warnings, 24 covers listed. Mockup render ok. ARM build `firmware-pmr171-rx` ok; layout ok, bank 1 126928 B free. `make -s -C firmware check test` exit 0, 0 failed in every suite.

## Next

1. Key bar (16 covers): F11 cells are 16 rows (caps reach row 226) but the bar is rows 228-239, so key labels overlap the bottom lines (204/208-227) both ways: "accept", "drop", "hold: back", "MENU", "knob", "1-9", "move", "open" x2, "press", vswr "1-4 empty", the two links/linked bottom lines. Needs a layout call: bar at 224-239 and bottom lines ending at 223, or a shorter font for the bar.
2. Links page rows at 12 px pitch with 16-row text (6): "Laptop app" x2, "Audio", "In control" x2, "The laptop has the full screen.". Same call: row pitch 16 or a shorter font.
3. "B 14.003.000" under an orange fill x 23-296 y 55-208 (a popup's panel over the B line) and "Starting up" under the main strip y 0-15 (the strip's 16 rows miss its box at 1-16): each at its draw.
4. vswr marker for VHF/UHF bands ("marker 144.…") may still reach x 172; untested.
5. Then `COVERED_FAILS = True`.
