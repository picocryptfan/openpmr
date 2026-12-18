# flash-room-3: room in flash bank 1 for the open TX work

Written 16 Dec 2026 by the flash-room-3 job (pmr171-dev, Opus high), branch `flash-room-3` from master 31291e32.

## 1. Where bank 1 goes (master 31291e32, firmware-pmr171)
Measured from the ELF's symbols in 0x08020000-0x080fffff (`arm-none-eabi-nm -S -l`; with `-flto` the source file is the one
the debug info names, so inlined code counts to its caller). No link map was obtained: `-Wl,-Map,...,--cref` passed through
`EXTRACFLAGS` wrote nothing (the Makefile's own `-Map` comes later on the link line), and its `fw-i40h7.map` was not where the
copy looked; why is not known. The symbol table with debug lines gives the same per-symbol sizes.
Symbols in bank 1: 834,193 B. By file (B): no debug line (data tables, mostly LTO-merged) 151,392; pmr171_uiapps_glue.c 39,722;
ui_driver.c 26,866; pmr171_cat_glue.c 22,616; oproto.c 21,388; stm32h7xx_it.c 20,282 (PendSV_Handler 11,610); audio_driver.c 19,528;
pmr171_uikeys_glue.c 19,274; pmr171_ft8_glue.c 19,120; pmr171_oproto_glue.c 17,052; radio_management.c 12,700; pmr171_dec_glue.c 11,358;
codec2.c 11,234; newlib math.h inlines 11,102; decrx.c 11,060; wspr_rx.c 10,936; main.c 10,760; pmr171_mainview_glue.c 10,184;
uhsdr_hw_i2s.c 10,168; pmr171_tuner_glue.c 9,104; pmr171_uimodes_glue.c 7,894; uiapps.c 7,272; ui_spectrum.c 7,248; pmr171_js8_glue.c 7,168;
freedv_uhsdr.c 7,124; pmr171_chanui_glue.c 6,472; chanui.c 6,044; ui_lcd_hy28.c 5,754; uikeys.c 5,466; fdmdv.c 5,448.
Biggest symbols (B): codes1 40,960 and codes0 40,960 (codec2 newamp1 codebooks, float); AudioDriver_RxProcessor 12,840; Pmr171Ft8_Tick 12,040;
PendSV_Handler 11,610; UiDriver_TaskHandler_MainTasks 10,712; Pmr171UiKeys_Poll 10,182; MchfHw_Codec_HandleBlock 10,168; oproto_msg_decode 9,820;
main 9,044; decrx_feed 8,840; cat_usb_service 8,792; on_msg (oproto glue) 8,596; oproto_frame_msg 8,302; wspr_rx_step 8,192;
Pmr171Tuner_Tick 8,040; CatDriver_HandleProtocol 7,612; row_set (uiapps glue) 7,404; RadioManagement_SwitchTxRx 6,768; FreeDV_SetMode 6,702;
Pmr171Js8_Run 5,908; OTG_FS_IRQHandler 4,688; push_rec 4,260; FilterPathInfo 4,224; apply (uikeys glue) 4,200; __pow_log_data 4,168;
twiddleCoef_512 4,096; UiSpectrum_Pmr171Spectrum 3,972; Pmr171ChanUi_Tick 3,928; gt_alpha5_root 3,840.

## 2. What changed
1. `-Os` for cold code only (commit 016a2de4, `uhsdr/mchf-eclipse/Makefile`, `PMR171_OS_FW` and `PMR171_OS_DRV`), as a
   target-specific `EXTRA_CFLAGS += -Os` after the `-O2`. Under `-flto` GCC keeps each function's compile-time optimization level.
   Files: firmware/ `oproto`, `uiapps`, `chanui`, `uikeys`, `uimodes`, `cat/cat_dispatch`, `aprsapp`, `keyscreen`, `chansets`,
   `fmapp`, `musicapp`, `settings`; drivers/pmr171/ `pmr171_uiapps_glue`, `_cat_glue`, `_uikeys_glue`, `_oproto_glue`,
   `_mainview_glue`, `_uimodes_glue`, `_chanui_glue`, `_menu_glue`. All run from the main loop; none defines an interrupt
   handler, and no interrupt file names their functions. Left at `-O2` on purpose: `ui_driver.c` (holds `UiDriver_Callback_AudioISR`),
   `radio_management.c` (TX switching), the TX, tuner, protection, CW and hop glue, the GPS, UART, BT and PTT-pin glue (IRQ handlers),
   the DSP, audio, codec2 and decoder code, and the store (`ui_configuration.c`, `uhsdr_flash.c`, `chanstore`).
   Their code still calls the same functions in the same order: only instruction selection and inlining change. Not measured: how
   much slower the screens draw (no radio in this job).

## 3. Sizes (from `tools/build-uhsdr.sh`'s layout line)
| image | bank 1 free before (31291e32) | after (016a2de4) | gain | sectors 8-9 used before / after |
|---|---|---|---|---|
| firmware-pmr171 | 66,088 | 112,708 | +46,620 | 259,343 / 256,987 |
| firmware-pmr171-rx | 144,092 | 188,208 | +44,116 | 237,783 / 235,427 |
Both print `layout ok`; warnings 36 before and after; errors 0. Sectors 8-9 gain 2,356 B as well (settings.c's strings there).
If #61 (64,496 B free) and #6 (60,592 B) gained the same 46,620 B, they would sit 45,580 B and 41,676 B over the 65,536 B floor (not built).
Checks on 016a2de4: flash guard host test 59 checks, 0 failed (`guardtest`, the one host test the build runs); layout, legacy symbols,
eeprom, nor, pins (`--full`), saicheck and bool order all print ok, with their negative tests ok. A rebuild of 016a2de4 alone gave `tools/build-uhsdr.sh firmware-pmr171` exit status 0 (the first run's status line was lost to a copy step in the job's wrapper).
The full host suite was not run (brief: the merge-check queue does). No other host test builds the Makefile.

## 4. Bigger wins that change something (the owner's call, not done)
1. codec2 newamp1 codebooks `codes0` and `codes1`: 81,920 B of `float` in bank 1. As `int16` with a scale, about 40,960 B back,
   but the decoded values change unless every entry fits exactly (not checked): FreeDV 700D needs a listen test.
2. More of the image at `-Os`: `ui_driver.c` (26,866 B) once the audio callback moves to a file of its own; `radio_management.c`
   (12,700 B) and the TX glue are TX paths, so they stay `-O2` unless the owner says otherwise. Gain not measured.
3. `pow` from newlib (`__pow_log_data` 4,168 B plus code): `powf` where float is enough changes results in the last bits.
4. Earlier estimates, not measured here (`flash-budget.md` §3): JS8 dictionary repack 25-35 KiB, compressed fonts and word lists
   20-40 KiB; both sit mostly in sectors 8-9, so they help bank 1 only if something then moves down.

## 5. Docs out of date
`docs/reports/flash-budget.md` §3 item 6 (`-Os` on UI-only files) is done here. Device steps: none run; the next radio session should
walk the screens, the settings app and CAT once and note any slower drawing.

Next: the coordinator's merge check on this branch.
