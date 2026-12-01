# ui-keys report

Branch `ui-keys` in both repositories. Running record; Next at the end.

## Done
1. Key map (main `see log`): `firmware/uikeys/` (one map per screen, `uk_map`), stock code to key (`uk_key_of_code`), band list, typed frequency, step, key line, sleep. Host test `test_uikeys` 157 checks, 0 failed (passed at its first run).

## Next
Fork glue: queue key events from `Pmr171Keys_Scan`, apply in the main loop, mic ladders on ADC3 in 7 and 10.
