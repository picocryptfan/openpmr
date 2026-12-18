# tx-protect: SWR, PA temperature, battery and TX timer protection

Job of 29 Nov 2026, branch `tx-protect` in both repositories. Brief: `docs/briefs/tx-protect.md`. No device, no flashing.

## Commits
- Here: `420b403` `firmware/txprotect` and its tests; `127634d` panelsim stubs; docs: this report and `docs/stock-firmware.md` § 3 (one line per limit on how ours differs).
- Fork: `8b209dc9` glue, TX check, tick, trip actions, status text, settings, menu (all under `PMR171_BOARD`; the plain builds as upstream).

## Items
1. `firmware/txprotect` (C11, `test/test_txprotect.c`, 0 failed). Tests: temperature, battery low and high (HF and 2 m) both ways with hysteresis; 25 in a row and the reset by one good result; ticks without a new result don't count; the latch held while PTT is held and released on release; the step-down while keyed and its end at unkey; the timer at 40 and 60 s with PTT held, OFF, restart at key-up, unkeyed time not counted; unknown and out-of-range inputs and settings; the scan flag. My first run failed one of my own asserts (it expected `tripped` on the tick after a trip; the header says only the trip tick): the test was wrong and was fixed.
2. Glue `drivers/pmr171/pmr171_txprotect_glue.[ch]`. In `RadioManagement_SwitchTxRx` (every key source: PTT, CAT, tune, CW) the answer sits after the hardware bound and before TX lock and region lock. While keyed, only a trip refuses. The tick runs after the main loop's 10 ms block (`UiDriver_TaskHandler_MainTasks`); the meters glue passes each new SWR result. Trip: `Board_SetPaBiasValue(0)`, `Board_EnableTXSignalPath(false)`, expander 2 bits 3 and 4 to 0 (their receive level, so the existing mask allows it; no allow-list change), then unkey (`RadioManagement_Tune(false)` in tune, else `SwitchTxRx(RX)` when possible, retried each tick). Hot while keyed: `SetPowerLevel(PA_LEVEL_MINIMAL)`, restored at unkey. Held means PTT/dah line or CAT PTT.
3. Status text: shown the way UHSDR shows its TX errors (red, centred in the scope, 1 s with `HAL_Delay`, as UHSDR does), after the unkey or on a refused key-up, once per PTT press: VSWR-HIGH, HIGH_TEMP, LOW_VOLTAGE, HIGH_VOLTAGE, TOT-TIMER (the stock shows no text for it), NO TX: MODEL, FREQ, PA TEMP, BATTERY, SETTING.
4. Settings: VSWR-THRESHOLD is UHSDR's own id 426 (`EEPROM_VSWR_PROTECTION_THRESHOLD`, also the stock's id), OFF (1) or 2-10. Its default is 3 on the PMR-171 build only (the upstream build keeps 1), and the menu text says why. The brief asks for both "no default changes" and a default of 3; I read the first as being about the new ids. TOT-TIMER: new id 437, `EEPROM_PMR171_TOT_TIMER`, 40-60 s or 61 OFF, default 60 (`EEPROM_FIRST_UNUSED` 438), in the PMR-171 group of the Configuration menu.
5. `docs/stock-firmware.md`: the VSWR-THRESHOLD, TOT-TIMER and TX protection rows.

## Limits as built (PMR-171 row; TBR-119 and Q900 have no rows, so key-up is refused)
- Units: degC, 10 mV (the meters' battery, VOLTMETER applied), Hz. The scale is known: protect-trace's battery values are adc-meters' 0.1 mV compares (55001, 175099, 180099); /100 gives 10 mV.
- PA temperature: refused from 71 degC, cleared at 64 or below. The brief says "at or above 70, below 64", but the stock and `meters_temp_high` say above 70 and at or below 64; ours follows the code.
- Battery: low at or below 5.50 V, cleared from 5.52 V. High from 18.01 V on HF and 17.51 V on VHF/UHF, cleared at 17.49/17.99 V or below. The high side's clear point isn't traced, so it mirrors the low side's 10 mV dead band (my choice). HF means below 100 MHz (a guess at what the band check means, medium).
- Valid readings: -40 to 125 degC and 1.00 to 50.00 V. A reading outside that, a missing battery reading (0 until read), a TX frequency of 0, no table row, or a setting out of range refuses key-up with its own reason. The model comes from `pmr171_rfpath_model`, as for the meters, so until it is set, key-up is refused (NO TX: MODEL).
- SWR: above the threshold for 25 new results in a row trips. NaN or under 1 counts as above. The scan flag resets the count (my choice; the stock leaves the count as it was). The glue never sets the flag yet; the scan job will. Trims were passed as x1 when this was written; now forward and reflected take setting 876's scale (`firmware/meters/meters.c:79`, `:204`) and the trips take the more cautious neighbouring band's trim (tx-vu-4.md).
- Timer: counts only while keyed, at every power level, and unkeys at the limit (60.00 s, not past it). Out of range while keyed: 60 s.

## Checks on `127634d` / fork `8b209dc9`
- `make -C firmware check test`: every suite ok, txprotect 0 failed, si5351 and flash store included. hamlib 33/33 (7 answers differ from the radio, as at codec-bus). pytest 18 passed. panelsim 5/5, 0 new warnings. `tools/pinmap/check.py` 84/85 pass, IDR 4/4.
- `both`: 5 and 38 warnings. `firmware-pmr171`: 37 warnings (37 at the base, none new, none in changed files); layout, EEPROM, pins (42, allow-list 42) and SAI 15/15 pass. negtest: 5 pin problems, as it should. boot: rc 0, 4 warnings.

## Findings for the review
- This image drives neither PB1 nor PA9 (`Board_EnableTXSignalPath` does nothing on this board), and the DAC isn't started. `Board_SetPaBiasValue` writes DAC channel 2 only, while the stock zeroes both channels. The job that drives TX must add channel 1 and PB1/PA9 to the trip path.
- The status text blocks the main loop for 1 s (UHSDR's own pattern). It only runs unkeyed.

## What a device run would confirm
1. Each refusal shows its text: force each reading in a test build (temperature 71, battery 5.50 V, battery 18.01 V, model unset), or with the owner at the radio.
2. On a mismatched load with the owner's OK for the key-up, the SWR trip unkeys and shows VSWR-HIGH, and PTT must be released to key again.
3. With TOT-TIMER 40, TX unkeys at 40 s and a held PTT doesn't key again.
4. While keyed, the expander 2 bits 3 and 4 and the DAC read 0 after a trip (SWD read).

Next: none for this job. The coordinator merges (fork first), then an Opus xhigh review before any image holding it is flashed.
