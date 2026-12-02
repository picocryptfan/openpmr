# pictures-q report

Job pictures-q (budget 24), branch `pictures-q`, code commit in the log as "panelsim: Modes list scene; mockup-shot and compare: js8tx and modes". Main repository only; no firmware, fork or mockup change.

## Added
- panelsim scene `modes` (`tools/panelsim/main/sim_main.c`, `check.py` MAIN_SCENES): `pmr171_mode_keys` = 0x1FB (CW unticked), then `Pmr171UiKeys_Double(KEY_MODE)` (MODE twice), 50 steps. 14.200 MHz USB, so USB is "now", CW "off".
- The `js8tx` scene already existed (js8-tx-2: three-frame message, frame 2 keyed, text "Q2DEF SNR -12 TNX FER CALL").
- `tools/mockup-shot.js`: `mockup_modes` (mk 0x1FB, popup modes, row 1) and `mockup_js8tx` (the mockup's own `S.js8.tx`, the same message). No hook in the mockup was needed.
- `tools/panelsim/compare.py` SCENES: `js8tx`, `modes` (a small merge with rx-waterfall-3 is expected there).
- Checks: `check.py` 20/20 scenes pass, host build 0 warnings, main build 0 new fork warnings (run on the commit before this report; the report changes docs only).

## Last ticked mode
`uikeys.c` 283-288: a MODE press in the list refuses to untick the last ticked mode (message UK_MSG_ONE, no change), as the mockup does (`popKey`, screen-mockup.html 576). Same rule.

## Modes list: mockup left, radio right (`build/panelsim/cmp_modes.png`)
Popup box (x 24-296, same top and row pitch), amber frame, "Modes" and "MODE ticks" header, rows "on MODE" / "off", "  now" on USB, highlighted row, key line "knob move, MODE tick, MENU pick": all the same in layout, colours and text. Drawn by `pop_frame`, `pop_row`, `mode_row`, `draw_list`, `pop_y` in `pmr171_uikeys_glue.c` (262-410). In the popup box 4054 of 46784 px differ at tolerance 48; from the zoom, glyph shapes (mockup's IBM Plex Mono, the radio's bitmap font), not position. Differences outside the popup are the main view's known ones, not the list's:
1. Frequency: mockup 14.074 (its default), radio 14.200 (scene's). Scene setting, not a bug.
2. Status strip: mockup "2.7k AGC-M PA H 5 W 21:22", radio "3.2k AGC-S PA 2W" and no clock (sim has no RTC; filter, AGC and PA text differ by the scene's settings).
3. Scope and waterfall under the popup differ (synthetic input vs the mockup's noise).
Against `docs/screen-plan.md`: the plan has no Modes list (no match for "mode list", "Modes", "press list"). The list is in the mockup and the radio only; the plan needs a section (box, rows, key line) when the next job writes it.

## JS8 sending: mockup left, radio right (`build/panelsim/cmp_js8tx.png`)
Layout is the same: header strip, the decode table and "Heard" column, the "To Q9YOU" reply block, the red "TX 2/3 Q2DEF SNR -12 TNX FER CALL" line at rows 212-221 (text identical), key line below.
1. Status strip right end: the mockup overprints the clock ("SNR -12" over "21:12"); the radio has no clock in the sim (its strip draws `pmr171_js8_ui.c` ~96 with `Pmr171Js8_TxView`). The real radio with a clock may overlap too: check on the device (not verified).
2. "TX" in the strip: the radio shows "TX" in a brighter red than "2/3" (two colours); the mockup is one red. Seen in the zoom, unmeasured.
3. Seconds and underline bar: mockup "13 s", radio "8 s"; the amber bar under the strip is longer on the radio. Both follow the clock (mockup `Date.now()`, radio sim ms), so not a difference of design.
4. Key line (rows 229-238): the mockup "MENU hold: apps" (key and amber "MENU", dim "hold: apps"); the radio "MENU hold" both amber-bold, then "apps" dim. The text pair comes from the key-bar tables (mainview.c 139, uikeys.c 483 for the main bar `{"MENU", "hold: apps"}`); the JS8 bar's own table in the radio was not traced (out of calls).
5. Decode table and Heard list rows 44-89 differ as in the plain `js8` scene (font, not content).
6. The mockup's sending view has only `{fr, n, t}`: no AUTO mark for an automatic reply, no run states; the radio's `Pmr171Js8_TxView` has `run` and `autoreply` and draws AUTO (`pmr171_js8_ui.c` ~210). The mockup needs both if the pictures are to be compared for them (the sim never sets autoreply).

## Next
- Plan for the next radio job, from the lists above: (a) trace the JS8 key bar and the strip clock; (b) a js8tx scene with `autoreply` true and the mockup's matching state; (c) add the Modes list to `docs/screen-plan.md`; (d) make the mockup's strip not overprint the clock.
- Merge `compare.py` with rx-waterfall-3's entries.
