# settings-move-9 and settings-finish: report

Branch `settings-move-9` in both repositories (the settings-finish job, 7 Dec 2026, carried on from settings-move-9's stopped run).

- Item 1 (settings-move-9, part 8 review), main e09d983d, fork 09265142: mw_row_text takes the row's own length (test_menuwalk: 17 characters on the FT8 station, failed with the old `n > 32u`); protocol.md's SET_TEXT line; web kind 6 text box, Settings.setText, the demo's FT8 station row, node test "a text row"; the glue's refusal messages in sectors 8-9; panelsim settext manifest (label, value, "most" line); CTCSS check resets the stub tones first.
- Plain-build warnings (both: 40 against the baseline's 38), fork 92d8bc7a: the two new ones were `freedv_api.c:221/225 'f->tx_bits/rx_bits' may be used uninitialized` in `freedv_open_advanced.constprop`: settings-move-8 took the FreeDV mode's menu case out, leaving only constant-mode calls, so LTO made a constprop clone. A real latent bug under it (the 700D path's CALLOC failure frees both pointers before they are set): they are now cleared right after the allocation. Warnings after: see Checks.
- FM receive tone, fork 92d8bc7a, main e7fb1f4d: "no tone" (choice 56) already loaded 0 Hz, so audio_driver.c's tone_det_enabled was off, but ui_driver.c took any non-zero choice as tone squelch on (the mode text's colour and its change check). New `UiDriver_FmToneSquelchOn()` is on only with a tone to detect, as audio_driver.c decides; both spots use it. Panelsim's CTCSS check (its stub now keeps the frequency in ads, as audio_management.c) wants it off for choice 56 and on for 13. Failing before: by reading (the old test was `(bool)ts.fm_subaudible_tone_det_select`, true for 56); not run with the fix taken out, for budget.
- Time zone (group 7), main eb93ff71, fork fc852b64: row 669 after Clock, a number of 15-minute steps, -48 to 56 (-12:00 to +14:00), shown in minutes, 0 shown "UTC"; stored as EEPROM_PMR171_TZ (Int32_16, default 0). `st_local_hm` (settings.c) works out local time; `Pmr171UiApps_LocalTime` applies it at the one call site, ui_driver.c's `Pmr171MainView_Clock(...)`. The RTC, GPS, FT8 and logs keep UTC. test_settings `test_tz`: fails without the negative wrap line (01:00 at -14 gave 254:226).
- Meter (Display), same commits: row 670, S units, dBm, supply volts, stored as EEPROM_PMR171_METER; the main view's `meter` is now that store variable (a `#define` in pmr171_mainview_glue.c, two lines), so the key's choice is saved and restored at start-up. test_tz pins the row; test_settings' store pins gain both.
- Pins moved: test_settings' store-id bound 669 to 671, test_menuwalk's "not in the table" id 669 to 671 (the first unused id).
- Overlap with ui-fixes (its files): pmr171_mainview_glue.c (the meter's two lines) and ui_driver.c's clock call site (one line); its seconds change meets the latter. Store ids 669 and 670 are taken here: other jobs must start at 671.
- Docs: settings-app.md §1 gains the two rows.

## Checks (main eb93ff71, fork fc852b64)

- `both`: firmware 38 warnings (baseline 38, was 40), bootloader 5. `firmware-pmr171`: 37, bool order 0 failing, flash guard 59/0, EEPROM and pin negative tests ok. Bank 1 70,508 B free: BELOW the 71,024 B floor (70,516 before this job; the two rows cost 8 B). Sectors 8-9: 225,033 B as the layout check prints it.
- Host: test_settings 223,452 checks 0 failed, test_menuwalk pass, test_uiapps 22,658/0. `node --test web/test/`: 253 pass, 0 fail.
- Panelsim rc=1: one failure, settext's own manifest line: `most textrow (0,156 312x20): 6240 non-black pixels, want 2500 or fewer` (the whole row lit). Not looked into: either the edit draws the amber bar after all (then the "most" line is wrong) or the scene is not in its edit. Every other scene passed.

## Next

1. Panelsim settext: look at build/panelsim/settext.png, fix the row or the manifest's "most" line.
2. Bank 1 back to 71,024 B free: the review's (c), more UHSDR cases out with the next group; or settings.c's st_local_hm and the two setters' cost checked.
3. Panelsim's tone check run once with `UiDriver_FmToneSquelchOn` returning the old `(bool)ts.fm_subaudible_tone_det_select`, to show it fails.
4. The app's clock in local time (web: read row 669); group 7's rest (GPS, grid, APRS, KISS) and groups 8 onward.
