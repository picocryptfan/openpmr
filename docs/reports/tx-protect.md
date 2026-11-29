# tx-protect: SWR, PA temperature, battery and TX timer protection

Job of 29 Nov 2026, branch `tx-protect` in both repositories. Brief: `docs/briefs/tx-protect.md`. Running record.

## Done
- Item 1, `firmware/txprotect` and `test/test_txprotect.c`: commit below. Host tests: temperature, battery low and high (HF and 2 m) both ways with hysteresis; 25-in-a-row and its reset by one good result; latch held while PTT is held, released on release; step-down while keyed; timer at 40 and 60 s with PTT held, OFF, restart at key-up; unknown and out-of-range inputs; the scan flag.

## Limits as built (PMR-171 row; TBR-119 and Q900: no rows, key-up refused)
- Units: degC, 10 mV (meters' battery, VOLTMETER applied), Hz. protect-trace's battery values are adc-meters' 0.1 mV compares (55001, 175099, 180099): /100 gives 10 mV. Scale known (adc-meters, high for the arithmetic).
- PA temperature: refused at 71 degC and up, cleared at 64 and below. The brief says "at or above 70, below 64"; the stock and `meters_temp_high` say above 70, at or below 64: ours follows the code.
- Battery low: refused at 5.50 V or less, cleared from 5.52 V. High: from 18.01 V on HF, 17.51 V on VHF/UHF, cleared at 17.99 or 17.49 V (the high side's clear point isn't traced: a chosen 10 mV dead band like the low side's). HF: below 100 MHz (the band check's meaning is a guess, medium).
- Valid readings: -40 to 125 degC, 1.00 to 50.00 V; outside, or unknown: key-up refused with its own reason (NO TX: PA TEMP, NO TX: BATTERY, NO TX: FREQ, NO TX: MODEL, NO TX: SETTING).
- SWR: over VSWR-THRESHOLD (2-10; 1 off) for 25 new results in a row trips: PA off, unkey, VSWR-HIGH, held until PTT is released. NaN or under 1 counts as over. The scan flag resets the count (the stock leaves it as it was: a chosen default).
- TX timer: 40-60 s, 61 off; counts only keyed, restarts at key-up, unkeys at the limit at every power level, held until PTT is released (TOT-TIMER shown). Out of range: key-up refused; while keyed, 60 s applies.
- Hot while keyed: power to the lowest level for the rest of that transmission, no unkey.

Next: item 2, the fork glue (`drivers/pmr171/pmr171_txprotect_glue.[ch]`, hook in `RadioManagement_SwitchTxRx`, tick after the 10 ms block in `UiDriver_TaskHandler_MainTasks`).
