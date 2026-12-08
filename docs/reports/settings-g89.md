# settings-g89: groups 8 (Links) and 9 (Radio) into the table

Branch `settings-g89` in both repositories (base main ce7f6d67, fork 52334aa3, `integ-8`). Final: main 57054cee, fork 8a915088.

- Group 8, main 84d939f3, fork 82a4e24e: USB to the PC 436, RS-232 CAT 438, PTT by USB RTS 409 (`EEPROM_ENABLE_PTT_RTS`, TX flag as the link's `tx_ids` had it).
- Group 9, main 59b22b55, fork 8a915088: fan on at 498, fan follows temp 499; tuner on 566, auto tune at SWR 567, accepts SWR 568, time limit 569, readings 570, state 571 (info, text from `Pmr171Tuner_StatusText`, zero text "none"), all six TX flag; low voltage cutoff (keyless 0x1008: the enable bit alone) and low voltage at 387 (the threshold bits alone, row value 0.1 V = stored + 30, shown x100 mV).
- Setters set the value alone, as UHSDR's cases did; each is read where it is used. No row starts a tune. Store ids and format unchanged. Defaults chosen: SWR rows as lists 1.5-8.0 (67 choices), so `st_choices`' cap went 64 to 80; an info row with no choice shows `st_text_value`'s text.
- Cases and menu entries out: CONFIG_PMR171_USB_SDR, _RS232, CONFIG_CAT_PTT_RTS, _FAN_TEMP, _FAN_AUTO, _TUNER, _TUNER_AUTO, _ACCEPT, _TIME, _STEPS, _STATE, MENU_LOW_POWER_SHUTDOWN, CONFIG_LOW_POWER_THRESHOLD. Kept: their enum values (build-fixed ids); `tx_ids` in `pmr171_menu_glue.c` still names CONFIG_CAT_PTT_RTS (no item left, harmless).
- Tests: test_settings TX flags, store pins and the info-row rule (tuner state: no choice) extended; test_menuwalk groups 8 to 10, positions +2. panelsim set: 12 rows in the value-alone walk, TX rows refused while transmitting, LOW_POWER_CONFIG's bits each row its own, no tuner row makes `Pmr171Tuner_Busy`. Web V1 aliases for the 12 old labels (threshold v + 30). Failing first: test_settings failed (row 99 TX flag, unpinned rows) and test_menuwalk (groups == 8) before the pins moved; the new panelsim checks NOT shown failing (no calls left).
- 57054cee: panelsim's main build failed to link (`pmr171_fan_temp`, `_auto`: the lights glue isn't in the sim); the sim now defines both.

## Checks

- Build on fork 8a915088 (main 59b22b55): rc 0, 36 warnings, bool order 0 failing of 169, layout ok, bank 1 free 83,284 B, flash guard 59/0, eeprom ok. ELF `/home/user/Work/pmr171-open-source/build/flash/settings-g89-8a915088.elf` (9,267,364 B).
- node --test web/test/ on 59b22b55: 263 pass, 0 fail. Host on 59b22b55: test_settings 230,237/0, test_menuwalk ok, test_uiapps 25,512/0.
- panelsim on 59b22b55: FAILED (the link error above); not run on 57054cee.
- make check test on 59b22b55: stopped by me after about 40 min at the budget, no failure seen in its log up to si5351.

## Next

1. On 57054cee: `tools/capped.sh 6G timeout 1500 ~/Work/.venv/bin/python -I tools/panelsim/check.py` and `make -s -C firmware check test`; fix what fails.
2. Show the new panelsim checks fail: low voltage setter writing the whole byte; `ST_F_TX` off PTT by RTS; then revert.
3. Groups 7, 10, 11 and `menu-out`.
