# menu-quiet-1 report

Fork branch `menu-quiet`, fix at 10502ed6 (base e013b29d). Main branch `menu-quiet`, report only. Lines below are `drivers/ui/menu/ui_menu.c` at e013b29d.

## Rows fixed (each action now runs only when `var_change`; a real change or set-to-default still runs it as UHSDR did)
- 2319 `MENU_SPECTRUM_MAGNIFY`: `UiDriver_SpectrumChangeLayoutParameters` (cleared and redrew the scope, the owner's flashing).
- 2409-2410 `MENU_SPECTRUM_MODE`: `UiDriver_SetSpectrumMode`, `UiSpectrum_ResetSpectrum`.
- 992, 999 `MENU_FM_DET_SUBAUDIBLE_TONE`: `AudioManagement_CalcSubaudibleDetFreq` (the change's result is now kept in `var_change`).
- 1021, 1028-1029 `MENU_FM_TONE_BURST_MODE`: `tone_burst_active = 0`, `AudioManagement_LoadToneBurstMode`.
- Audit: 2085 `MENU_CW_DECODER_BLOCKSIZE`: `CwDecode_Filter_Set` on every read.
- Audit: 2143-2148 `MENU_TCXO_MODE`: with no sensor, every read forced `var_change` and so `RadioManagement_TcxoSetMode` and `UiDriver_CreateTemperatureDisplay` (draws outside the row); now forced only when the mode is not already off.
- Audit: 2207 `MENU_TCXO_C_F`: `RadioManagement_TcxoSetUnit` on every read.
- Audit: 4347-4350 `CONFIG_CAT_IN_SANDBOX`: `cat_band_index = 255` on every read with the sandbox off (the uikeys glue's band memory could be reset by a read).
- Audit: 5008-5010 `MENU_CW_DECODER_SHOW_CW_LED`: `Board_RedLed(OFF)` on every read with the LED off.

## Audit, left as is (write the same value back, or only repair an out-of-range value)
2182/2186 `display_rx_iq` (same as `ui_configuration.c:1288`), 2714 `tx_disable`, 3331 volume clamp to max, 3651 `xverter_mode`, 4190 tune tone's `menu_var_changed` restore, the clamps inside the `UiDriverMenuItemChange*` helpers. `UiMenu_GetSystemInfo`, the filter path, IQ, band power and coupling handlers, `Pmr171Fm_MenuItem` and the channel import rows act only on a change or set-to-default. The font row (2479) was already guarded.

## New check
Not written: the budget ran out (see Next). No check yet shows it failed before the fix.

## Checks (on fork 10502ed6)
- `tools/build-uhsdr.sh firmware-pmr171`: rc 0, warnings 37, errors 0, bool order 163 files 0 failing, flash guard 59 checks 0 failed.
- `tools/check-pmr171-layout.sh` on fw-i40h7-pmr171.elf: layout ok, bank 1 838740 B used, 78764 B free.
- Not run (budget): `firmware-pmr171-rx`, `both`, panelsim, `make check test`.

## Next
1. Builds `firmware-pmr171-rx` and `both`, layout check, panelsim, `make -s -C firmware check test` on 10502ed6.
2. The host test or panelsim scene of brief step 3: render every row with `MENU_RENDER_ONLY` and stub `UiSpectrum_Init`/`UiSpectrum_ResetSpectrum` as counters; run it on e013b29d (should fail) and 10502ed6.
