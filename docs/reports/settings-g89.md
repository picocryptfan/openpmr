# settings-g89: groups 8 (Links) and 9 (Radio) into the table

Branch `settings-g89` in both repositories (base main ce7f6d67, fork 52334aa3, `integ-8`).

## Rows moved

- Group 8, main 84d939f3, fork 82a4e24e: USB to the PC 436, RS-232 CAT 438, PTT by USB RTS 409 (`EEPROM_ENABLE_PTT_RTS`; TX flag, as the link's `tx_ids` had it).
- Group 9, main 59b22b55, fork 8a915088: fan on at 498, fan follows temp 499; tuner on 566, auto tune at SWR 567, accepts SWR 568, time limit 569, readings 570 (all TX flag), tuner state 571 (info, TX flag, text from `Pmr171Tuner_StatusText`); low voltage cutoff (keyless 0x1008, the enable bit) and low voltage at 387 (the threshold bits, shown as 0.1 V x 100 mV: stored + 30).
- Setters set the value alone, as UHSDR's cases did; each is read where it is used (audio driver, UART, CAT, lights and tuner ticks, ui_driver). No setter starts a tune.
- Defaults chosen: the SWR rows are lists ("off", 1.5 to 8.0), so `st_choices`' cap went 64 to 80; an info row with no choice takes its text from `st_text_value` (zero text "none").

## Cases removed and kept

- Out of `ui_menu.c` and `ui_menu_structure.c`: CONFIG_PMR171_USB_SDR, _RS232, CONFIG_CAT_PTT_RTS, CONFIG_PMR171_FAN_TEMP, _FAN_AUTO, _TUNER, _TUNER_AUTO, _ACCEPT, _TIME, _STEPS, _STATE, MENU_LOW_POWER_SHUTDOWN, CONFIG_LOW_POWER_THRESHOLD. Enum values kept (UHSDR's ids are build-fixed); `tx_ids` in `pmr171_menu_glue.c` still names CONFIG_CAT_PTT_RTS, harmless with no item.

## Tests

- test_settings: TX flags, store pins and the info-row rule extended (the tuner state: no choice, text from the glue). test_menuwalk: groups 8 to 10, positions + 11.
- panelsim set: the 12 new settable rows in the value-alone walk; TX rows refused while transmitting; LOW_POWER_CONFIG's bits each row its own; no tuner row starts a tune (`Pmr171Tuner_Busy`).
- web: V1 aliases for the 12 old labels (threshold + 30).

## Next

- Checks running (chain in the job's tmp/sg89-run); then the fail-before demos.
