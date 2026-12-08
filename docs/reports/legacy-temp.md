# legacy-temp: the meters own the PA temperature read; UHSDR's LO temperature probe out

Brief `docs/briefs/legacy-temp.md`. Main `legacy-temp`, fork `legacy-temp` (base main 6077e3ab, fork 108d2787).

## Done
1. `meters_tick` (firmware/meters) owns the 80 ms read cadence. Test `test_meters` `test_tick`: failed before (`meters_tick` undeclared), passes after. Main commit: see git log "legacy-temp step 1".

## Next
Step 2: the glue calls `Pmr171Meters_Tick` next to `Pmr171TxProtect_Tick`; `STATE_HANDLE_POWERSUPPLY`'s PMR-171 read goes.
