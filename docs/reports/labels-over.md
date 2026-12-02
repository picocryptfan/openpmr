# labels-over report (2 Dec 2026)

Branch `labels-over`: main 7dd5424 (code), fork 46ac192a. Base main 310e7a3, fork 9e98889b.

## Item 1: edge labels typed over the grid (fork 46ac192a)
- `UiSpectrum_DrawFrequencyBar()` (ui_spectrum.c, main view) draws both edge frequencies with `Pmr171Font_PrintOver()` (glyph pixels only, no box), still after each scope update (`Pmr171MainView_AlertDraw(true)` follows it). Each label keeps its last text, x and width; a changed label first calls `UiSpectrum_Pmr171Repaint()` on its old box (the alert's path: background, grid, centre line, its columns' trace drawn whole next frame). No scope: widths reset, nothing drawn.
- The dB label: the radio draws none (no ref-dBm text in ui_spectrum.c or the glue; the mockup's drawSpec has `ref+' dBm'` top left). The brief assumed one; I followed the code and added none. It would also sit where the alert line is typed.
- The amber mark: not identified. It sits left of the low edge label, at the scope's bottom and the waterfall's top rows. No picture was looked at (out of calls), so this is still open.

## Item 2: the scan's frequency in the scan alert (main 7dd5424, fork 46ac192a)
- The mockup's scan alert (`chLine`) shows no frequency, so it goes after the direction: "SCAN band down 14.074.000" (VFO-mode band or channels scan, the big frequency's format). Channel-mode lines unchanged.
- chanui gains `scan_hz` and `chanui_scan_hz()`; a stop clears it. The glue's `scan_tick()` sets it on each retune while the scan runs and marks the line dirty, so the alert repaints per step.
- test_chanui: new checks for the band and channels lines with a frequency and for the clear on stop.

## Checks (on main 7dd5424 + fork 46ac192a)
- test_chanui: 0 failed. panelsim check.py: 25/25 scenes pass, 0 warnings. No ARM build, no full suite (the brief).

## Finding
- The brief's merge-check wait, `pgrep -f merge-check.sh`, matches the calling shell itself (its own command line holds the pattern), so it waited 590 s on itself. Use a bracketed pattern (`[m]erge-check.sh`).

## Still differs from the mockup
- Label antialiasing blends toward the scope background, also over the trace's fill. No ref-dBm label (above). Pictures (main, split, spec, l25, l12 against vMain) not compared.

## Next
1. Look at panelsim's main, split, spec, l25, l12 and a scanning scene; identify the amber mark (a leftover gets removed).
2. Decide whether to add the mockup's ref-dBm label (it collides with the alert line).
