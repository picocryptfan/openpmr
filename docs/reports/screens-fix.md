# screens-fix: the mode screens' strip, the PA heat note, the note's end (21 Dec 2026)

Branch `screens-fix`, from master 55747a5f. Brief: `screens-fix` (the sitting of 21 Dec and the screen audit, draft PR #207), then `screens-fix-2` (the build error below). Paths: `UM` = `uhsdr/mchf-eclipse/drivers/pmr171/pmr171_uimodes_glue.c`, `G` = `.../pmr171/pmr171_mainview_glue.c`, `UI` = `uhsdr/mchf-eclipse/drivers/ui/ui_driver.c`; line numbers are master's at 55747a5f. No radio. Aram's PR #200 not touched.

## Done (code commit 339f344a)
1. Mode screens' strip. Cause: the volts, the tune's T and the TX sign exist only in the main view's strip (`strip_right`, G 207-243; the TX sign G 299-301), which draws nothing while a mode screen hides the main view; the mode strips (`dec_strip` UM 200-222, `fdv_strip` UM 321-339, `ft_strip` UM 428-445, JS8 `strip` in `pmr171_js8_ui.c` 106-140) never called them, and `ft_strip` printed a fixed "RX" (UM 440). Fix: `Pmr171UiModes_StripRight` draws the volts (green, yellow or red, as the main view) and the T (the tuner's icon colour) right to left from the clock's left edge; every mode strip calls it. `Pmr171UiModes_StripSig` (volts, colour, icon, keyed) joins each strip's change test, so a change redraws the strip within the 100 ms poll. The text screen (CW, RTTY, PSK) gets a red "TX" first while keyed, as the main view's; FT8/FT4's "RX" is a red "TX" while keyed; FreeDV's existing "TX" now also shows for any key-up, not only its own sender; JS8 keeps its own red or amber TX mark.
2. PA heat guard. Cause: `txpr_tick` sets `hot_keyed` and `power_min` (`firmware/txprotect/txprotect.c` 280-286) and the glue steps the power down (`pmr171_txprotect_glue.c` 204), but nothing returned a text, so only the meter fell. Fix: while `power_min` holds, `Pmr171TxProtect_Tick` returns "PA HOT: POWER TO LOWEST" (`TXPR_HOT_MIN_TEXT`, `txprotect.h`), drawn again every 900 ms as the watt pass's note (so it stays up the whole TX); it goes first, and the watt pass note waits while it shows.
3. The note's end. Cause, from the code: every note (SWR trip and others) clears the spectrum's area and prints over it (`UiDriver_ShowTxProtect`, UI 3057-3075); its end calls `UiSpectrum_Init` (UI 565-576), which repaints the area blue whatever lay there; with a panel or the apps screen open, `UiSpectrum_Redraw` then returns at once (`ui_spectrum.c` 2200), so the area stays blue until another panel opens and closes; with a mode screen up, the blue lay over it the same way. Fix: at the note's end, the apps screen or a mode screen, when up, is drawn again whole in place of the spectrum (`Pmr171UiApps_Redraw`, `Pmr171UiModes_Redraw`); otherwise the spectrum is drawn and an open panel is drawn again on it (`Pmr171UiKeys_Redraw`). When the panel closes, its uncover redraws the spectrum as before. Not seen on the radio: the order of events at the sitting is from the code, not a capture.

## Fix round 2 (code commit d4cc7c18, brief `screens-fix-2`)
- The coordinator's build of 67ff3dfb failed: UM 162 and 183, "passing argument 3 of 'Pmr171MainView_VoltsText' from incompatible pointer type", and the bool order check failed on UM (it does not compile). Cause, as Aram found in his own build: in UM, `bool` is UHSDR's `int` where `pmr171_mainview_glue.h` is read and `_Bool` in the file's body, so the body's `bool warn` is not the prototype's `bool*`.
- Fix, Aram's: `Pmr171MainView_VoltsColour(char* out, size_t n, uint16_t* colour)` in G, with no bool in its prototype, calls `Pmr171MainView_VoltsText` with its own `bool`; UM's two calls use it (they never read the warn). The other new calls in UM (`Pmr171Tuner_Icon`, `Pmr171Font_Width`, UM's own `StripRight`, `StripSig`, `Redraw`) have no bool pointer.
- The same check also listed `../../firmware/build/radio/js8_tables.c` as not compiling ("compilation terminated"), a generated file. Not looked into, and not known whether it follows from the build stopping at UM; the next build settles it.

## Not done
4. Channel screen (BAND held), the waterfall filling the screen while scrolling: cause not found. Read: the channel list is full screen (`pmr171_chanui_glue.c` 264-268) and hides the main view when it opens (322); its close starts a staged uncover with a clear (307-312, `Pmr171UiKeys_UncoverClear`); `UiSpectrum_Redraw` stops only for a panel, the apps screen, an uncover or SSTV (`ui_spectrum.c` 2200-2205), not for the list; the waterfall's rows come from `Pmr171MainView_WaterfallRows` (G 571-576). What would settle it: a panelsim scene that scrolls the list and records each frame's waterfall rows, or the owner's description of which rows fill (list open, or after it closes).
5. Watts and SWR on the mode screens: Aram's now, on top of #211 and #200 (brief `screens-fix-2`); not in this branch.
- Left as it was, not in the brief: FT8's sending line `ft_tx` (UM 494-500) still says "TX even: off" while the panel sends.
- `Pmr171UiApps_Redraw` skips the update question and the model question (`fu_up`, `ma_q`): their own draws were not read, so a note over them is left until they redraw.

## Defaults chosen
- The heat note's words: "PA HOT: POWER TO LOWEST", upper case as the other protection notes.
- The heat note goes before the watt pass note when both hold (both mean the lowest step).
- Round 2: the wrapper's name and shape are Aram's, as the brief gives them.

## Tests
- Round 1: none run (the build was stopped at 01:56 UTC after waiting on the build lock behind merge check check-198).
- Round 2: `tools/build-uhsdr.sh firmware-pmr171` on d4cc7c18, started 07:06 UTC, waited on the build lock the whole time behind the merge check in `check-205` ("waiting: a merge check is running") and was stopped at 07:21 UTC by its process group, checked gone (brief: stop past 15 minutes). So d4cc7c18 is not compiled yet: not known whether it builds clean.
- Panelsim not run: a merge check was running the whole time (brief: heavy runs wait).
- No host test covers these glue files; no host test file changed.

## Next
1. `tools/build-uhsdr.sh firmware-pmr171` on d4cc7c18 (or the branch's last commit): 0 errors, the bool order check at 0 failing (UM and `js8_tables.c`); fix any warning in the changed files.
2. Panelsim scenes `text`, `ft8`, `fdv`, `fdvtx`, `js8`, `js8tx` (`tools/panelsim`): check the strip's right side (volts, T) and the red TX in the keyed scenes; `fdvtx` and `js8tx` must still pass their boxes.
3. On the radio, receive only: open the PA panel, let a note show (for example a refused key-up's note), and check the panel comes back after 1 s.
