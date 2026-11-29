# rx-config: the stock's receive levels, labels and BW key on UHSDR's settings

Brief: `docs/briefs/rx-config.md`. Branch `rx-config` here (from `10c519a`) and in the fork (from `pmr171` at `92390809`). No device, no flashing. Written 29 Nov 2026 UTC. Items 1-4 and 6 done; item 5 (labels, BW key, long presses) not started (budget).

## Commits
- Here: `0aa3323` (item 1, `firmware/rxpanel`, `firmware/cat` pass-through, tests), `40c13d2` (item 6, doc), report commits.
- Fork: `240aefe9` (items 2-4).

## Items
1. `firmware/rxpanel` (new): the 12 controls' range, step, default, wrap, display (IFG + 20, AGC I-V/OFF, A/B) and CAT command, multiplier, offset and clamp; B gives RFG 0-48 step 1. One row for every model and variant (the PMR-171's, `stand_in` = 1). `firmware/cat` now passes 0x0D, 0x0E, 0x11-0x17 and 0x1E-0x20 through as the wire byte; 0x29 (RIT) is now d0 - 60, as 0x2A. Tests: `test_rxpanel` (new: fails without the module): every control's table, edges, step up and down, top and bottom (wrap for AGC and A/B), 33 CAT cases, 10 commands that are no panel level, B's range, step and clip, the display strings, models 0-7 and an unknown one on the PMR-171 row. `test_cat`: line 180 expected 30 for SPK_VOL d 40, now 40 (the brief's change); 7 new checks (0x0E 200, 0x13 150, 0x16 0, 0x17 7 passed through; 0x29 70 gives +10, 200 gives +60; 0x2A 0 gives -60).
2. Glue `set_level`: each panel level through `rxp_from_cat` (A/B applied) onto the field rx-panels names: RFG the gain word, A/B `pmr171_ab` (clips RFG, resends), IFG `agc_wdsp_conf.thresh` + `AudioDriver_AgcWdsp_Set`, AGC `agc_wdsp_conf.mode` + `switch_mode` = 1 + set, SQL `ts.fm_sql_threshold`, NR `ts.dsp.nr_strength` + `nr_params.alpha` while NR is on (as ui_menu), NB `ts.dsp.nb_setting`, PEAK, BAS, TRB `ts.dsp.*` + `AudioDriver_SetProcessingChain`, SVOL the speaker gain, HVOL `pmr171_hvol`. RIT (0x29): `ts.rit_value` within UHSDR's -60..60 and `dial_moved`; RIT is on while nonzero (UHSDR's own rule). Unchanged: 0x0F (mic) and 0x10, 0x23 and 0x24 (set nothing, fields untraced). 0x2A (XIT): UHSDR has no XIT field, so it sets nothing.
3. Config ids 486 `EEPROM_PMR171_RFG` (0-100, default 40), 487 `EEPROM_PMR171_AB` (0-1, default A), 488 `EEPROM_PMR171_HVOL` (50-80, default 73, stored only, its target untraced); `EEPROM_FIRST_UNUSED` 489. No existing id or default changed. PLL glue: every tune sends `spipll_r1(pmr171_rfg, ...)`; the 14 start-up words are `spipll_r1(pmr171_rfg, 0)` in place of 0x014001; `Pmr171Pll_SetGain` retunes at the last frequency in receive, and in TX holds the change until `Pmr171Pll_Poll` (CAT main loop) sees receive.
4. Hooks: `set_band` maps stock index 0 to `BAND_MODE_160` and 1-13 to UHSDR 0-12 (80 m ... 70 cm) through `UiDriver_SelectBandMemory`, refused in TX; `in_tx` from `ts.txrx_mode`; `tick` `HAL_GetTick`; `cat_ctx_set_model(CAT_MODEL_PMR171, saved model 0-7 or 6)` at CAT init.
6. `docs/hardware-reference.md` SPI4 section: one line on our R1.

## Brief against the code
- A/B's pins: exp4-setting's step drives expander 4 pins 15 and 8 high for B, but `rfp_exp4.h` keeps pins 15 and 8 out of every mask (exp4-range: high in transmit). Following the code: A/B is saved and narrows RFG; no pin moves. Needs the coordinator's call.

## Defaults chosen
- CAT 0x13 with B: the CAT clamp 0-100, then B's 0-48. 0x14 and 0x16 clamp to the panel range after the offset. 0x20 (peak): d x 250 Hz, clamped 200-5000, a guess (the stock's scale was not read). NR steps 5 everywhere ("10 at the ends" left out). SVOL 0-30 (the stock's max setting, 8-30, not kept). The glue's row uses the saved model and any variant. RFG's start-up words use the static default 40 if the settings load after `Pmr171Pll_Init` (order not checked); every tune uses the loaded value.

## Checks (fork `240aefe9`, here `40c13d2`)
- `make -C firmware check test`: cores clean, every suite ok, rxpanel 0 failures, flash store 10/10 (on `0aa3323`; nothing in `firmware/` changed after). `make -C firmware hamlib`: 33/33 passed (6 answers differ from the radio, the tool's own note). panelsim 5/5 scenes, 0 new warnings. `pytest -q` in `pmr171/`: 28 passed.
- `both`: 5 and 38 warnings (the brief's 5 and 38). `firmware-pmr171`: rc 0, 37 warnings (37 at the base, so none new); layout, EEPROM and pins ok, saicheck 15/15. `firmware-pmr171-negtest`: 5 pin problems found, as wanted. `firmware-pmr171-boot`: 4 warnings, 11 pins on its allow-list of 11, no flash writer. `tools/pinmap/check.py`: 84/85 OVI40 pins (pass), IDR reads 4/4.

## A device run would confirm
1. Each CAT level moves its UHSDR field (0x13-0x16, 0x1E-0x20, 0x0D, 0x11, 0x12; read over SWD).
2. RFG changes the R1 word on SPI4 and the noise floor; a 0x13 in TX goes out only back in receive.
3. 0x1D selects each UHSDR band; 0x29 70 gives RIT +10.

## For the panel screens job
Draw from `rxp_row(model, a)`, `rxp_step`, `rxp_show`; A/B through `pmr171_ab` and `Pmr171Pll_SetGain`; HVOL needs its target traced.

## Next
Item 5 in the fork, from `240aefe9`: FM named NFM/WFM from `FLAGS2_FM_MODE_DEVIATION_5KHZ` with MODE long press toggling it; FM widths two-sided (7.2k, 10k, 12k) by a label table beside `FilterPathInfo`; the BW key stepping `PATH_ALL_APPLICABLE` per mode with the 62-step test; RF long press toggling `pmr171_usb_sdr` with an SDR label. Then the A/B pin decision above.
