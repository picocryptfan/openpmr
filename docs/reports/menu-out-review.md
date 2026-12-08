# menu-out-review: report

Reviewed main 34894985 and fork 108d2787 against base main 0646a4b4 and fork 5f0570ab. Review only: no code changed, no tests or builds run (the coordinator runs panelsim and `make check test`).

Verdict: fix first (finding 1), unless the owner accepts losing those three features until they have rows. Finding 2 needs the owner's word.

## Findings, ranked by harm

1. Three radio features are gone with no other way in. Broadcast FM (`pmr171_fm_glue.c:172` `Pmr171Fm_MenuItem`), the QRSS/DFCW CW beacon (`pmr171_cwtext_glue.c:307` `Pmr171CwBeacon_Start`) and the Koch trainer (`pmr171_koch_glue.c:29` `Pmr171Koch_Start`) were only ever called from the base `ui_menu.c` (lines 2363, 3872 and 3905). A grep of the image and the link finds no other caller. Their settings (FM frequency, volume and presets, beacon mode and dot length, Koch lesson, speed and spacing) and the Bluetooth "Module Family" info line went with them. Steps: flash 108d2787; hold MENU then press 0 and get the "nothing" message; neither the radio's Settings page nor the app's lists an FM radio, beacon or Koch row. `docs/coverage.md:16` and `:22` list broadcast FM and the Koch sender as radio features. The brief said "nothing's behaviour changes because its menu entry went"; the job report doesn't name these. Fix: Settings rows (with start and stop actions) or an app for each, before the menu goes.
2. Settings the PMR-171 image still reads that nothing can change now. Each one keeps its saved value or default, because the store load (`ui_configuration.c`) is untouched:
   - `ts.freq_cal`: `ui_driver.c:1038` `osc->setPPM`, the RX and TX frequency.
   - TX IQ balance per band (20 entries) and RX IQ (5).
   - `ts.iq_freq_mode`: audio, TX and spectrum.
   - `ts.cw_offset_mode`: `radio_management.c:623, 1329, 1503`, the CW TX frequency.
   - `ts.xverter_mode`: `radio_management.c:2242`.
   - `ts.tx_mic_boost`: `tx_processor.c:382`.
   - `ts.stream_tx_audio`: `tx_processor.c:1063`.
   - ALC release and input gain, used with the compressor at CUS.
   - `ts.dbm_constant`: `pmr171_rfpath_glue.c`, `ui_spectrum.c`.
   - TX mute time, RX codec gain and voltmeter calibration.

   Whether those values are right for the owner's radio is not known. MENU_READ or a V1 backup on the current build, before flashing, would settle it. After the merge, a V1 backup no longer carries these settings, and fixing a wrong one takes a new build. Fix: rows for at least frequency calibration, the TX IQ balances (TX-flagged), dBm calibration and the CW offset. The FWD/REV sense swap is read only in the non-PMR-171 branch (`radio_management.c:1993`), so it does no harm. Of the 270 entries, only the ones named here were traced.
3. Keys: no fault. The only setter of `ts.menu_mode` (`ui_driver.c` 7372-7411) is compiled out, and start-up sets it to 0 (`uhsdr_main.c:193`). The glue's menu branches are dead, and nothing sends `P171_UA_MENU` any more: only its enum is left (`pmr171_uikeys_glue.h:16`). Apps then 0 gives the "nothing" message. The diff doesn't touch MENU short, MENU hold or the knob press. Dead code to clean up later: `UK_S_UHSDR`, `uhsdr_has` and `P171_UA_MENU`.
4. Link: no fault. MENU_READ, SET_* and the pushes go through `look_row` and `row_change`, and so through `Pmr171UiApps_RowSetLink` with its TX refusals. Rows still get `MW_ITEM` (`menuwalk.c:204`, equal to UHSDR's `MENU_ITEM`), so the pushes still fire. `SetMore`, `PassBegin` and `SetCancel` do nothing now. `web/` is unchanged, so the V1 aliases are untouched.
5. TX: no fault.
   - The removed UHSDR TX items can't be reached at all.
   - The Settings table and its flags are not in the diff, and neither is `ui_configuration.c`, so the TX Lock and TX range defaults hold.
   - `ui_driver.c` loses only menu redraws (`DisplayMessageStop` still calls `UiSpectrum_Init`).
   - The panel items keep their RX-only guard (`pmr171_menu_glue.c:86`); the 6 row items go through `row_set`'s TX policy.
   - Compressor, NB, notch frequency and DSP state are set exactly as the base handlers set them (same fields, clamps and calls; DSP is still skipped in FM, line 126).
6. Generic build: the code keeps the removal inside the PMR-171 switches.
   - The Makefile filter applies only with `-DPMR171_BOARD`.
   - The `ui_driver.c` and `ui_lcd_layouts.c/.h` changes sit under `#ifndef PMR171_BOARD`.
   - `ui_sysinfo.c` is built in both. Its body is moved line for line (0 lines differ), and its PMR-171 includes sit under `#ifdef`.
   - The moved functions are declared in `ui_menu.h` and `uhsdr_board.h:178`.

   Whether it compiles is not known: it wasn't built. `tools/build-uhsdr.sh` with the generic target would settle it.
7. `test_menuwalk`: the new check covers the old risk. The old one checked that the link held UHSDR's TX items until RX and refused its actions. Now no UHSDR item can be reached (no `tx_ids`, `action_ids`, `UiMenu_UpdateItem`, `MenuDescriptor` or `groups[]`; ids 5, 0xA004 and 0xD00C not found), and the FM deviation, TX tone and SWR rows keep the TX flag. It is a check on source strings; the stronger guard is the 20 names in `tools/legacy-symbols.txt`. The other rows' TX flags rest on `test_settings` and were not re-checked here.

Next: the coordinator decides on finding 1 (a fix job: FM, beacon and Koch rows) and asks the owner about finding 2.
