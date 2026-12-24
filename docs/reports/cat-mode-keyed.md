# cat-mode-keyed (22 Dec 2026): tx-integration-review-3's H1 and M1

Branch `cat-mode-keyed`, off master 9dbee000. Host tests only: no radio, no key-up.

## H1: confirmed on master, fixed
- FT-817 CAT's mode set (07, cat_driver.c:1129) had no keyed check: FmDevSet5khz, `ts.cw_lsb` and RadioManagement_SetDemodMode all ran while keyed.
- bebf769e: `firmware/test/test_ft817mode.c`, which cuts the FT817_MODE_SET case and RadioManagement_SetDemodMode out of the sources as written. On master: 47 checks failed (keyed 07 with AM, FM, FM-N, CW, CW-R, DIG, PKT and LSB answered ACK and changed the mode; CW-R set `cw_lsb`; FM-N cleared the 5 kHz deviation; SetDemodMode keyed turned translation on for CW and moved the dial).
- fb4e5da3: keyed, 07 answers NACK (0xFF) and returns before the deviation, `cw_lsb` or the mode is touched. Not keyed, it works as before (the test checks AM, CW-R, FM-N, the mode in use and an unknown mode). After it: 15 failed, all in the SetDemodMode part.
- f54f8655: the guard in RadioManagement_SetDemodMode itself (PMR171_BOARD only): keyed, it returns before anything. After it: 0 failed.

## Callers of the mode setters, and which run while keyed
Every caller of RadioManagement_SetDemodMode, UiDriver_SetDemodMode, Pmr171Cat_ModeApply, UiDriver_SelectBandMemory and the A/B swap, on master 9dbee000:
- FT-817 07 (cat_driver.c): keyed until fb4e5da3; now refused.
- Stock CAT glue_set_mode (pmr171_cat_glue.c:272) and the link (pmr171_oproto_glue.c:413), the two callers of Pmr171Cat_ModeApply: refuse keyed.
- Stock CAT glue_set_band (cat_glue.c:767): refuses keyed.
- Mode key glue (pmr171_modekey_glue.c:177, :228, :231): the check at :167 refuses unless RX; that it covers :228 and :231 is from review 3 (:211 there), not rechecked here.
- Menu glue (pmr171_menu_glue.c:92): refuses unless RX.
- UHSDR's mode keys (ui_driver.c:7120, :7127): refuse in TX and tune.
- A/B swap: RadioManagement_ToggleVfoAB's one caller is UiAction_ToggleVfoAB (ui_driver.c:1404), which returns keyed (:1391).
- Band list and keypad (pmr171_uikeys_glue.c band_to): both SetDemodMode calls sit behind `txrx_mode != TRX_MODE_TX`.
- UiDriver_ChangeBand (ui_driver.c:3752): keyed check from review 3, not rechecked here.
- UHSDR's menu (ui_menu.c:3664): not in the PMR-171 image (Makefile menu-out filter).
- Touch paths (ui_vkeybrd.c:391, :663, :791; UiAction_ChangeDigitalMode from ui_lcd_layouts.c): whether the PMR-171 can reach them is not checked.
- Channel mode (pmr171_chanui_glue.c set_mode): runs keyed on master; see M1.
- Tune, the CW senders (cw_gen.c, the keyer), the digital senders (JS8, FT8, APRS, WSPR, beacon, decoder glue): none calls any of the setters above (searched by name). SwitchTxRx and Pmr171TxCarrier_CwTx read `ts.dmod_mode` and never set it; CW's TX translation is RadioManagement_GetRealFreqTranslationMode, which takes the mode as it is.
So no caller needs a mode change while keyed, and the guard in SetDemodMode changes no TX switch-over.

Left by the guard: the channel recall sets `cw_lsb` before SetDemodMode, and its filter, split, tones and power around it, all while keyed on master; only the mode stays. On master that recall can run keyed (the dial in channel mode, keys_glue.c:427 to chanui_glue.c:422): it raises power and moves the TX frequency mid-TX, and with this guard it now also leaves the next channel in the old channel's mode after the unkey. #260 (open, approved) stops the keyed recall, so #260 merges before or with this PR (review-311, 22 Dec).

## M1: real on master; #260 (open) stops it; #277 keeps that
- Master: Pmr171ChanUi_Tick (pmr171_chanui_glue.c:422) runs `act(chanui_turn())` keyed; in channel mode chanui_turn returns step(), CUI_A_RECALL (chanui.c:313), and act() calls recall() at once: mode, filter, frequency, split, tones and power. With f54f8655 the mode stays, the rest still applies.
- #260 (075a6194): act() only writes the request (want_put, :262-264); apply_named runs from the tick only when not keyed and not scanning (:667), and from the A/B path only when not keyed (:383). The keyed step recalls nothing until RX, so Crypt's key-up check and the relay rule see the new channel at its own key-up. No change made for M1.
- #277 (57153319) holds 075a6194 and adds a restore-pending condition to both applies (:390, :728).
- Not checked: Pmr171ChanUi_PowerOff (#260 :618) calls apply_named with no keyed check, from UiDriver_SaveForRestart and the power-off save (ui_driver.c:5446, :5476 on 075a6194); whether either can run keyed was not traced.

## Tests, on f54f8655
test_ft817mode ok (0 failed); test_cat passed; test_catmode 64751 checks, 0 failed; test_catfreq_glue ok; test_catptt_glue ok. Full host suite not run (merge-check queue).

## Firmware build
Firmware build (tools/build-uhsdr.sh firmware-pmr171) on f54f8655: rc 0, 0 errors, 36 warnings, 136 s; flash guard 59 checks, 0 failed; saicheck pass; layout ok, bank 1 87,088 B free.
