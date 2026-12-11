# bank1-room: read-only tables out of bank 1 into sectors 8-9

Base: master 7ba5f026, fork 9ea087d6. Final: master ea29d5d9, fork 04f911c4. Sizes from the base ELF's symbol table.
- `von_Hann_1024` 4,096, `von_Hann_512` 2,048 (`ui_spectrum.c`, fork e0773e80): read only by the scope's window function (inlined in the scope redraw).
- `waterfall_*` colours, 5 x 130 (`waterfall_colours.h`, e0773e80): only `memcpy`'d into RAM (`sd.waterfall_colours`) by the waterfall setup.
- `blank` 480 (`pmr171_scope_glue.c`, e0773e80): read only by `UiSpectrum_Pmr171Zoom`.
- `rxp_rows` 244, `cwp_rows` 184 (`firmware/rxpanel`, 7d7a522b): read only through `rxp_row`/`cwp_row` (inlined into the panels and key handling).
- `HID_KEYBRD_Codes` 232, `_Key` 130, `_ShiftKey` 130 (`usbh_hid_keybd.c`, fork 04f911c4): read only by `UiDriver_HandleUSB_Keyboard`.
- `oproto_dcs` 208 (`firmware/oproto`, ea29d5d9): read only by `chanui_text`. `wspr_sync` 162 (`firmware/wspr`, ea29d5d9): read only by the decoder (`dtrial`, `wspr_rx_step`; the encoder's copy is not in this image).
- Why they qualify: check 5 finds no handler reaching them by direct calls. For the last four I also traced every caller chain in the first build's disassembly up to its root: each ends only at `Reset_Handler` (the main loop), and no function on any chain has its address stored in code literals, `.data`, `.text` or `.bank2_ro`. Not covered: a pointer built with movw/movt, and a stored data pointer to a table (none of these is passed out, except the row pointers `rxp_row`/`cwp_row` return to main-loop callers). No reader runs while the store erases or programs, because the store also runs only in the main loop.
- Tried and put back: `SQRT_von_Hann_256` (1,024, `audio_nr.c`). Check 5 failed with `PendSV_Handler > spectral_noise_reduction_3`, so the noise reduction runs in PendSV, not the main loop.
- Bank 1 tables left alone: calibration (`eepromcal_table`, `stock_plans`), TX (`tab` txcarrier/txrefuse, the TX policy plans, `pmr171_step_levels`), keys (`keys_pmr171_*` may carry PTT), and the audio and FreeDV tables (read from the SAI DMA callbacks or PendSV).

**Free space, before to after.** Full: bank 1 65,696 to 74,280 B (+8,584); sectors 8-9 14,265 to 5,685 B. Rx: bank 1 148,908 B, sectors 8-9 27,245 B after (rx not built before).
**Checks** (final commits): `firmware-pmr171` rc 0, warnings 36, layout ok; `firmware-pmr171-rx` rc 0, warnings 36, layout ok; `bank2-negtest.sh` 6 of 6 ok; host tests: test_rxpanel, test_cwpanel, test_uikeys(+rxonly), test_uiapps all pass, plus the 12 targets that build `oproto.c` or `wspr_enc.c`, 0 failed; panelsim (`tools/panelsim/check.py`, capped) cut off by my 280 s timeout (rc 124) on a busy machine and then stopped: its result is not known, so the coordinator should run it once
**Design A date:** 74,280 - 65,536 = 8,744 B above the floor. At about 1 KB a day, that is about 8 days, so design A must land by about 19 Dec 2026. Sectors 8-9 have 5,685 B left, so this method can free at most about 2.6 KB more before their 3,000 B floor.
