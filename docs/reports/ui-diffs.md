# ui-diffs report

Branch `ui-diffs` in both repositories: fork 137a0f6c; main 5226535 (panelsim), 3c62523 (mockup), plus docs. No ARM build, no device calls.

## Fixed
- JS8 key bar: `{"MENU", "hold: apps"}` as the main bar (was "MENU hold" / "apps"). Fork 137a0f6c, `pmr171_js8_ui.c` 28. Seen matching in `cmp_js8auto.png`.
- JS8 strip: "TX", "n/m" and the seconds now stop short of the clock, each clipped at `end` as the message already was. Radio 137a0f6c. Mockup `strip()` clips its parts before the clock, 3c62523: the picture now shows "Q2DEF SN" then "21:48", no overprint.
- TX mark: both parts were already one colour on the radio (red keyed, amber waiting); the brighter look was "TX" in the bold font. Now regular, 7 px gap, as the mockup. 137a0f6c.
- Mockup: "AUTO n/m" on the sending view's line for an automatic reply (message placed after the mark's width), a "JS8 auto reply" view button. 3c62523. Scene `js8auto` (autoreply set) in panelsim, `check.py`, `compare.py`, `mockup-shot.js`, 5226535. The radio and mockup lines match in the picture.
- `docs/screen-plan.md` §3a: the Modes list as built (07810ee).

## Checks (on 137a0f6c + 5226535 + 3c62523; later commits are docs)
- panelsim `check.py` on 798c233: "...21/21 scenes pass"; on 83f44c5: "panelsim: host build 0 warnings, main build 0 new fork warnings and 0 in panelsim's own files, start-up 20 commands from the doc, 23/23 scenes pass"
- No host test covers `pmr171_js8_ui.c` (only panelsim's main build); `test_uikeys` and `test_mainview` files untouched, not run.

## What differs: main (and lsb, fm, strong, split alike), `cmp_main.png`
1. Frequency 14.074 vs 14.200, S3 vs S9+0, B 14.076 vs 14.003, step 100 vs 500 Hz: scene settings.
2. Strip: mockup "2.7k AGC-M PA H 5 W 21:48", radio "3.2k AGC-S PA 2W", no clock (sim has no RTC). Filter and AGC are scene settings; the PA text differs in form ("PA H 5 W", level then watts, vs "PA 2W"). Left: needs the main strip's code and `test_mainview`, past the budget.
3. S-meter scale: mockup "+20 +40 +60" (cramped, the labels touch); radio "+20 +60", no "+40". Left: which is right is a design call; the mockup's three don't fit.
4. Tuning step: the mockup underlines the step's digit in amber; the radio draws no underline. Left: mainview drawing, not traced.
5. Spectrum: the mockup has a "-50 dBm" reference label top left; the radio has none. Edge labels: radio "14.176" / "14.224" on a row of their own, mockup's over the waterfall's top. Trace shape differs (synthetic input vs noise). Left: the Spectrum panel rows and the trace are on the leave-alone list.
6. Waterfall: the mockup shades the passband amber down the waterfall and marks VFO B (dotted, 14.076 in span); the radio draws a white centre line and no shading (B is out of span in the scene). Background: mockup dark brown noise, radio black (synthetic input, scope AGC). Left: waterfall drawing just merged; a fixed reference needs scope AGC off (rx-waterfall-3 Next 3).
7. Key line: same text and colours.

## JS8 (`cmp_js8tx.png`, `cmp_js8auto.png`)
- Same layout; decode rows differ by font only; seconds and the slot bar follow each side's clock. The radio strip runs to "SNR -12" as the sim has no clock to stop at.

## Left from the brief
- The FT8 and decoder key bars in `firmware/uimodes/uimodes.c` 276, 279 still say `{"MENU hold", "apps"}`; the mockup's dec and ft8 bars differ in content too (send, CQ, answer). Not named in the brief, so not changed.
- The spectrum-only and waterfall-only display choices have no scenes on either side; only the main scene's two areas were compared.

## Next
1. Main strip PA text form and the step underline (items 2 and 4) on the radio, with `test_mainview`.
2. Decide +40 on the S-meter scale; adjust the mockup or the radio.
3. Device: look at the JS8 strip with the real clock while sending (the clip is checked in the mockup only).
4. The FT8 and decoder key bars' "MENU hold" pairs, if wanted as the main bar.

# Part 2 (ui-diffs-2)

## Done
1. Strip PA text (main e1b5e1b, fork 118d4381): `mv_fmt_pa` gives the mockup's form, range then power: "PA L 5 W", "PA L 0.5 W", "PA L 50 mW", "PA H full". The glue passes `ts.power_level == PA_LEVEL_FULL` as the H range (as the CAT glue's high power) and `ts.power`. Default chosen: FULL has no watt figure in UHSDR's table (0 = max), so it reads "full", not a made-up 20 W. `test_mainview` covers six forms.
2. FT8 and text key bars (e1b5e1b): `{"MENU hold","apps"}` is now `{"MENU","hold: apps"}` in both, as the main bar. The other labels already name what each key does today (text: knob tune, ▲▼ scroll; FT8: knob pick, A/B slot, ◀▶ sort). `test_uimodes` checks both bars end with the main bar's MENU pair.
3. S-meter "+40" (2e5e41d): the mockup drops it; scale now "+20 +60", as the radio.

Mockup bar actions the keys don't do:
- Text view "press: mark": marks a line (no TX). About a day: a mark list in `uimodes` and its drawing.
- Text view "MENU: send", FT8 "press: answer", "MENU: CQ": all transmit, so not added. Each needs the send path for its mode and an owner-present key-up; days each.

## Step underline and display scenes
4. Step underline (798c233, coordinator's decision): `mv_step_char` puts it under the step's leading figure, so 500 Hz underlines the hundreds and 5 and 9 kHz the kHz; 0 and 10 MHz up give -1. `test_mainview` 66 now wants 4 for 5000 (it wanted -1); new checks for 500, 9000, 5, 50000. The brief's "500 gives 3" would be the dot: the code counts digits from the right as the mockup's [0,1,2,4,...], so the hundreds is 2.
5. Display-only scenes (83f44c5): `spec` and `wf` in panelsim (UiDriver_SetSpectrumMode after the settings load; the scope or waterfall area check skipped for the part not shown), `mockup-shot.js` (disp 1, 2) and `compare.py`. Pictures not made or compared (budget).

## Checks (main 83f44c5, fork 118d4381)
- `test_mainview` on 798c233: "test_mainview: 0 failed". `test_uimodes`: "test_uimodes: 109 checks, 0 failed".
- panelsim `check.py`: "panelsim: host build 0 warnings, main build 0 new fork warnings and 0 in panelsim's own files, start-up 20 commands from the doc, 21/21 scenes pass"

## Next (part 2)
1. Run `mockup-shot.js` and `compare.py` for `spec` and `wf`, look at both pictures, list what differs.
2. Device: "PA L 5 W" on the strip, the step underline at 500 Hz, and the FT8 bar.
