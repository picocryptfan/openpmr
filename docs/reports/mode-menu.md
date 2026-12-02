# mode-menu report

Branches: `mode-menu` here and in the fork; both carry the local wspr-glue-2 and wspr-screen merges.

1. MODE press opens the Modes list on the mode heard; MODE again closes with no change; the double press, `NEXT_MODE` and the sideband hold are gone from MODE's row (uikeys 9bc7cb9, fork c1a58943). The list's bar reads knob move, ▶ settings, MENU pick.
2. MODE hold opens the mode heard's settings page (`UK_A_MODE_PAGE`, sent on as `UK_A_PANEL`), on the main screen and on the mode screens (they pass MODE to the main map). Every mode has one: LSB and USB "LSB and USB", CW the keyer, AM, FM, DIGI, FreeDV, RTTY, PSK31, FT8, WSPR, JS8 their own (RTTY, PSK31, FT8, WSPR, JS8 still "none of its own yet"). A mode not in the list (SAM) gets "no job" and no page.
3. DIGI (`UK_MD_DIGI`, bit 11): `DEMOD_DIGI` with `DigitalMode_None`. Why it fell to FreeDV: UHSDR's `RadioManagement_SetDemodMode` turned `DigitalMode_None` into codec 1, which is FreeDV in this image; the fork now keeps None (radio_management.c). CAT/web `CAT_M_DIGI` and a channel's DIGI set None unless a DIGI mode is on already; the store already keeps `digital_mode`, so a power-off restores DIGI. DIGI's page: Sideband (USB first, `ts.digi_lsb`, applied at once) and AGC. DIGI shows as "DIGI" on the main screen.
4. Modes list rows: LSB, USB, CW, AM, FM, DIGI, FreeDV, RTTY, PSK31, FT8, WSPR, JS8 (12 rows). Mockup (9c0ffa5): DIGI row, `MDIGI` panel, press opens the list, hold opens `MPOP[mode]`, help and notes changed.
5. Tests: test_uikeys 9220 checks 0 failed (failed before: the MODE map row, the double codes, the tick, all rewritten to the owner's new behaviour; the tick and sideband-flip assertions went with the feature), test_uimodes 133/0, test_chanui 0 failed, test_cat passed.

Checks on 9bc7cb9 / fork c1a58943: FAILED. The fork's `PMR171_MODE_KEYS_DEF/ALL` (pmr171_modekey_glue.h) still said 0x7FF, so its static assert broke the ARM build (rc=2, 1 error) and panelsim's main build (2/32 scenes). The mockup render drew every scene with no script error. Fixed in fork 4e0e0506 (0xFFF); the ARM build, layout check (no .elf, so no free flash figure) and panelsim were NOT rerun on it. `make check test`: see the line below.

Defaults chosen: DIGI starts in USB (UHSDR's `digi_lsb` is not stored, so a power-off brings USB back); DIGI's page has AGC as its filter-side row, since no mode page has filter rows today.

Owner to try on the radio: MODE (list opens at once, MODE again closes); hold MODE in USB, FT8, FreeDV, DIGI; pick DIGI from the list, from the web app, from a channel, then power off and on: it should stay DIGI with no FreeDV screen.

Next
- First: rerun panelsim `check.py`, `tools/build-uhsdr.sh firmware-pmr171-rx` and the layout check on the fork's last commit; record free flash bytes.
- Panelsim scenes not added (budget): Modes list with DIGI (12 rows, check it scrolls), DIGI's page, main screen in DIGI. Add them to `tools/panelsim/sim.c`, `check.py` and `compare.py`.
- Docs naming MODE's double press and sideband hold: `docs/keys-plan.md`, `docs/screen-plan.md`, `docs/protocol.md` (status-archive is history, leave it).
- SET's "MODE key" row (`UA_R_MODEKEY`, the press-list presets, id 553) now sets a list nothing steps: remove it or repurpose; the coordinator decides.
- `UK_A_NEXT_MODE`, `UK_A_SIDEBAND`, `UK_A_MODE_TICK`, `uk_mode_next` are unused by MODE now; left in place for the old mask and SET.
- `make -s -C firmware check test` on 9bc7cb9: NOT finished; stopped at the call budget (no failure seen before the stop). Rerun it first.

## mode-menu-2

Stopped at the call budget (28). Branch `mode-menu` (main only; the fork is unchanged at 4e0e0506).
- Checks: panelsim `check.py` on fork 4e0e0506 with the new scenes: 33/35 pass, 0 new fork warnings. FAIL `modes` (and `modesdigi`): the Modes list (x 23-296, y 45-224) covers the bottom of the frequency text (y 24-54); `modesdigi` also has 12 more cover errors: its rows' text is redrawn over the old row's text while scrolling (FreeDV/RTTY rows "covered by" DIGI/FreeDV text, offset 2 px). Not diagnosed: whether the list's top y was 45 before the 12th row (check the list's geometry in `pmr171_uikeys_glue.c` `draw_list`). Not rerun: the first run of `modes` before my edit failed the same way (it still used `Pmr171UiKeys_Double`).
- Scenes added (`sim_main.c`, `check.py`, `compare.py`, `mockup-shot.js`): `modesdigi` (DIGI heard, list open, knob down 6 to JS8), `digipage` (hold MODE in DIGI: ok), `digimain` (ok); the `modes` scene now presses MODE once. Mockup scenes `mockup_modesdigi`, `mockup_digipage`, `mockup_digimain` render with no script error; the stale mode numbers of the FreeDV, FT8, WSPR and JS8 mockup scenes moved up one for the DIGI row. PNGs not read, so no picture comparison yet.
- Not done: item 3 (SET's MODE key row; it also touches the fork's `pmr171_uiapps_glue.c` cases `UA_R_MODEKEY`, `uiapps.c` rows/help/`UA_A_MODE_LIST`, `test_uiapps.c` `row_id`, and `web/settings.js` and `docs/settings-map.md` mention it; `uk_mode_next` is used only by `test_uikeys.c`, the three actions by nothing), item 4 (docs: `keys-plan.md`, `screen-plan.md:44`, `protocol.md`), the ARM build, layout check (free flash) and `make check test`.
Next: diagnose the list cover (first), read the new PNGs against the mockup's, then items 3 and 4, then the ARM build, layout check, `make -s -C firmware check test`.

## mode-menu-3

- Cause: 12 rows of 13 px moved the list's top from 56 to 46 (`pop_y`), over the frequency (y 24-54); and a row's 16 px text cell runs 3 px into the next 13 px row, so a row move redrew over the next row's capitals, and the regular-to-semibold change of a moved row redrew text over text. Fix (fork 6f78dd47): the band and Modes lists use 14 px rows, show at most 10 rows from y 56 and scroll a row at a time; a move clears the two changed rows, draws upper then lower, then the row under them; a scroll or jump clears the rows' area and redraws them. Panelsim `check.py`: 35/35 pass, no covers, 0 new fork warnings.
Next: item 2 (pictures), 3 (SET's MODE key row), 4 (docs), then the ARM build, layout check, `make check test`.
