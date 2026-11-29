# cw-cat: the CW panel's settings, and the CAT commands bw-cat-trace read

Brief: `docs/briefs/cw-cat.md`. Branch `cw-cat` here (from `8586a18`) and in the fork (from `pmr171` at `72687a85`). No device, no flashing. Written 29 Nov 2026 UTC.

## Commits
- Here: `5023b97` (items 1 and 3, with the first copy of this report), report commits.
- Fork: `5b855f47` (items 2, 4 and 5).

## Items
1. `firmware/rxpanel/cwpanel.[ch]` (new, rxpanel's row shape): KEY MODE 0-2 (AUTO-L, AUTO-R, KEY, wraps), STG 0-15, STF 400-2000 step 10, delay 0-50, 0x33 (d + 1 in 1-5, then 1-2), practice 0-1, speed 5-48 (0x35 and 0x08), decode 0-1, threshold 1-50; `cwp_from_cat`, `cwp_to_cat` (0x2E bytes, key mode 1/2/0), `cwp_step`, `cwp_show`. `rxp_param_byte`: the receive controls' 0x2E bytes. Test: `test_cwpanel` (new; fails without the module): table, edges, step and wrap, 40 CAT cases, a round trip for every value in range, 6 commands that are not CW levels, the display strings, the receive 0x2E bytes.
3. `firmware/cat`: 0x2F-0x37 pass the wire byte through (0x31, 0x32 no longer clamp here: cwpanel does); 0x2C passes d0; `enum cat_param_pos` documents 0x2E's 30 bytes beside `fill_params`; `cat_power_scale`, `cat_power_percent`, `cat_power_range_step`; 0x55-0x64 through new hooks `cal_get` and `cal_set` with `cat_cal_id` and `cat_cal_offset`; d17 truncated. Test: `test_cat` `t_cw_cat` (fails on the base: the functions and enum don't exist): each 0x2F-0x37 passed through and echoed, 0x2C 7, 0x28 255 gives 100, the scale (100 gives 10 and 20), the range step, each 0x2E position, the get and set reply per id, 0x5A echoes, no hook no reply, d17 1299 mV gives 12.

2. Glue `set_level`: after rxpanel, each 0x2F-0x37 (and 0x08) through `cwp_from_cat` onto UHSDR's field, applied as ui_menu does: KEY MODE `cw_keyer_mode` (AUTO-L iambic A, AUTO-R iambic A with `cw_paddle_reverse`, KEY straight), STG `cw_sidetone_gain`, STF `cw_sidetone_freq` (+ softdds, LO and decoder filter in CW), delay `cw_rx_delay`, speed `cw_keyer_speed` (+ `CwGen_SetSpeed` in CW), decode `cw_decoder_enable`, threshold `cw_decoder_config.thresh` = v x 1000. Practice: new id 489 `EEPROM_PMR171_CW_PRACTICE` (0-1, default 0), saved and reported only (bw-cat-trace has no meaning for it); `EEPROM_FIRST_UNUSED` 490. 0x33: RAM only (field untraced). `glue_fill_params`: 0x2E's 30 bytes by `enum cat_param_pos`, receive bytes through `rxp_param_byte`, CW bytes through `cwp_to_cat`; CMP and bytes 14-20 report 0 (no UHSDR field). `CW_SIDETONE_FREQ_MAX` 2000 under `PMR171_BOARD` (upstream 1000), so a 2000 Hz set survives a save.
4. 0x28: `percent_to_level(cat_power_percent(range, cat_power_scale(range, d0)))` onto UHSDR's five levels, never past FULL. 0x2C: `cat_power_range_step(range, d0, 2)`; the range is RAM, 0 at start, and changes only 0x28's scale. Neither keys TX or touches the TX policy; PTT stays on `set_ptt`.
5. 0x55-0x64: id 1 on `ts.pwr_adj[FULL or REF by ts.power_level][band]`, clamped to the menu's range (`TX_POWER_FACTOR_MIN` to MAX or MAX / 4), then `RadioManagement_SetPowerLevel` as the menu does; saved only by UHSDR's own settings save (pwr_adj is a calibration entry). Ids 2-10: RAM per band, read back, used by nothing, never saved (bytes 0-255; ids 3 and 7 -100..155). No flash, EEPROM or sector write from the handler.

## Brief against the code
- `cat_params_encode` (app-side, docs/12) uses other biases than bw-cat-trace's radio reading (HVOL + 0x32 against HVOL - 50, peak x 10 against Hz / 50). The order matches; the glue builds the bytes as bw-cat-trace read them and the codec is unchanged. Needs the coordinator's call.

## Defaults chosen
- CW defaults are UHSDR's (750 Hz, gain 5, delay 8, 20 wpm, decoder on, threshold 32): the stock's weren't read. 0x33's panel range 1-2 (the stock's two-way item). 0x28 reads the scale as a fraction of full power (units medium in the trace). 0x2C moves no UHSDR setting and applies in TX too (it only changes a scale). Range count 2. UHSDR's IAM_B and ULTIMATE report as AUTO-L or AUTO-R.

## Checks (fork `5b855f47`, here `5023b97`)
- `make -C firmware check test`: cores clean, every suite passed, cwpanel all passed, flash store ran. `make -C firmware hamlib`: 33/33 passed (6 answers differ from the radio, as before; the volt line now truncates). panelsim 5/5 scenes, 0 new warnings. `pytest -q` in `pmr171/`: 28 passed.
- `both`: 5 and 38 warnings. `firmware-pmr171`: rc 0, 37 warnings (37 at the base: none new); layout, EEPROM and pins ok (44 of 44), saicheck 15/15, flash guard 59/59. `firmware-pmr171-negtest`: 5 pin problems found, as wanted. `firmware-pmr171-boot`: 4 warnings, 11 pins of 11, no flash writer. `tools/pinmap/check.py` (venv python; the file isn't executable): 84/85 OVI40 pins (pass), IDR reads 4/4.

## A device run would confirm
1. Each 0x2F-0x37 set reads back in 0x2E bytes 21-29 (0x2F 0/1/2 as 1/2/0) and moves its UHSDR field (SWD).
2. 0x28 moves `ts.power_level` and nothing else; 0x2C with d0 = range flips the scale only.
3. A 0x56 set changes `pwr_adj` in RAM, survives only a UHSDR settings save; ids 2-10 are gone after a power cycle.

## Next
None for this brief. The coordinator merges the fork's `cw-cat`, then this one.
