# legacy-temp: the meters own the PA temperature read; UHSDR's LO temperature probe out

Brief `docs/briefs/legacy-temp.md`. Main `legacy-temp`, fork `legacy-temp` (base main 6077e3ab, fork 108d2787).

## Done
1. `meters_tick` (firmware/meters) owns the 80 ms read cadence. Test `test_meters` `test_tick`: failed before (`meters_tick` undeclared), passes after. Main commit: see git log "legacy-temp step 1".

2. `Pmr171Meters_Tick` beside `Pmr171TxProtect_Tick`; `STATE_HANDLE_POWERSUPPLY` no longer reads on the PMR-171. Test `test_txprotect` `test_meters_fed`: failed on a copy of meters.c whose PA temperature took the 4-read early value (224 of 257 ticks not refused before the first average), passes on the real one. Fork 9a5c7927.

## Next
Step 3: the LO temperature out (STATE_LO_TEMPERATURE, SoftTcxo, MX_I2C1_Init), list and negtest.
