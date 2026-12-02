# layouts report

Branch `layouts` in both repositories: main 25fa92d (code), fork 99c697a3. Budget 36.

## Item 1: five layouts on NR hold (main 769de1f, fork 99c697a3)
- `firmware/mainview`: `mv_disp[]` (share num/den and name) and `mv_disp_boxes()`, one table for the radio and the mockup. NR hold (`P171_UA_DISPLAY`) now calls `Pmr171MainView_NextDisplay()`: 1/3, 2/5, 1/2, waterfall only, spectrum only, wrapping.
- The glue's layout is the table's with the step's spectrum and waterfall boxes; `ApplyLayout` sets UHSDR's mode (DUAL, WATERFALL, SCOPE) and the split row; each step clears rows 67-239, then `UiSpectrum_ResetSpectrum`, `UiSpectrum_Init`, the key line. Set from SET or the menu while the main view is covered: applied at its next frame.
- Rows (top area 0-66; key line 224-239):

| layout | spectrum | waterfall | key line |
|---|---|---|---|
| 1/3 | 67-124 (58) | 125-239 (115) | over the waterfall's last 16 |
| 2/5 | 67-135 (69) | 136-239 (104) | over the waterfall |
| 1/2 | 67-153 (87) | 154-239 (86) | over the waterfall |
| waterfall only | none | 67-239 (173) | over the waterfall |
| spectrum only | 67-223 (157) | none | its own rows, cleared when hidden |

- Edge labels at the scope's bottom - 11, as ui-finish-3; with no scope they are not drawn (else they landed in the VFO line). The spectrum alone stops at the key line so they stay in view: a choice of mine, the mockup ran it to row 240.
- Buffer limits: the waterfall buffer holds 120 lines of 320 (`SPECTRUM_WFALL_LINES`). 1/3, 2/5, 1/2 fit (115, 104, 86 lines, one per row). Waterfall only (173 rows) draws 87 lines twice each (`ui_spectrum.c`, PMR-171 branch; UHSDR's own sum gave 86 lines three times). No waterfall: one line kept, never drawn, so no division by 0. The scope has no row buffer (its height only scales); UHSDR's floors (scope 24, waterfall 16) hold in every layout. `waterfall_frequencies` is 120 entries, indexed under the line count.
- Tests: test_mainview (new block: each layout's rows, 67 + spectrum + waterfall = 240 or + the key line for spectrum only, no gap or shared row, floors, the wrap), test_uiapps, test_uikeys: pass on main 769de1f.

## Item 2: kept across power-off
- Config id 561 `EEPROM_PMR171_SCREEN_LAYOUT` (0-4, default 0 = 1/3), `EEPROM_FIRST_UNUSED` 562. `_Static_assert`s: `UA_ID_END == UK_ID_MODE_KEYS` and the MODE key's unchanged; the old `UA_ID_SCAN_END == EEPROM_FIRST_UNUSED` became `UA_ID_LAYOUT == UA_ID_SCAN_END` and `UA_ID_LAYOUT + 1 == EEPROM_FIRST_UNUSED`.
- SET row "Screen layout" after Key labels (the five names); menu item "Screen Layout" (the web app's Settings list reads UHSDR's menu items), inserted after Scan Priority Channel: later menu ids shift by one.

## Item 3: the mockup
- `DISP` is the radio's table; NR hold steps it (`%DISP.length`), SET has the row. "Neither" is gone.

## Item 4: pictures
- panelsim scenes `main` (1/3), `l25`, `l12`, `wf`, `spec` (the last two now go through the layout).

## Checks
- Host, main 769de1f: test_mainview 0 failed, test_uiapps 25497 checks 0 failed, test_uikeys 7269 checks 0 failed.
- Not run: panelsim `check.py`. The merge check had no `DONE` line after two 270 s waits (last line: the negtest build), and the budget ran out. So the fork's change (99c697a3) and the sim scenes (25fa92d) have not been compiled at all: no ARM build, no panelsim build.

## Next
1. Once merge-check.txt ends with DONE: `tools/panelsim/check.py` on main 25fa92d + fork 99c697a3 (it compiles the glue, ui_spectrum.c, ui_menu.c and sim_main.c). Fix any build error first.
2. Look at `main`, `l25`, `l12`, `wf`, `spec` pictures against the mockup's five steps. Item 4's picture check is not done.
3. Web app: confirm "Screen Layout" shows in Settings and nothing keyed by menu item number moved (the new item shifts later ids).
4. Still differs from the mockup: the spectrum alone ends at the key line (the mockup's ran to row 240 before this change; now both stop at 224); the edge labels still sit on a background box (ui-finish-3).
