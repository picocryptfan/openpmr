# tx-fixes: tx-review's fixes to the TX protection

Job of 29 Nov 2026, brief `docs/briefs/tx-fixes.md`, branch `tx-fixes` in both repositories. Finding numbers are `docs/reports/tx-review.md`'s. No device, no flashing.

## Commits
- Here: `97f119a` (txprotect and meters cores, tests), `be82a8a` (EEPROM check, negative cases in `tools/build-uhsdr.sh`), `11fe37e`, `05ce5a9` (panelsim: txprotect core in its main build, stubs for the new tick and `HAL_GetTick`).
- Fork: `783b0291` (the glue and fork changes), `51512341` (glue: a field missed in the first build), `ce76bcae` (config: the VSWR step through a copy, it fixed a new `-Wdiscarded-qualifiers` warning).

## Findings and fixes
1. Re-key (1): the latch drops only after `TXPR_RELEASE_MS` 500 unkeyed with no key request (`txpr_in_t.key_req`, was `ptt_held`): `ts.ptt_req`, CAT PTT, tune, `Board_PttDahLinePressed()`, `CwGen_SenderBusy()`, and a key-up refused since the last tick (set in `Pmr171TxProtect_KeyUp`, since `HandlePttOnOff` clears `ts.ptt_req` before the tick sees it). A trip, and each latched tick with a request, calls `CwGen_AbortSending()` (digi TX buffer reset, sender cleared, interrupts off). Test `test_rekey`: a request at 310 ms is refused, 490 ms quiet after it still held, 500 ms allowed, then keys.
2. Off the audio clock (2, 9): `Pmr171TxProtect_Tick(HAL_GetTick())` and `HandlePttOnOff` every 10 ms of SysTick in the as-often part of `UiDriver_TaskHandler_MainTasks` (out of the `ts.sysclock` block under `PMR171_BOARD`); the PTT release timer reads `HAL_GetTick()/10`. `dt_ms` is 32 bits, no cap. Watchdogs: `TXPR_CLOCK_STALL_MS` 100 (`ts.sysclock` still while keyed: `NO TX: AUDIO CLOCK`), `TXPR_SWR_STALL_MS` 250 (keyed, threshold on, not in the scan: `NO TX: NO SWR READING`). Tests `test_watchdogs`: 90 and 100 ms clock, 240 and 250 ms SWR, a result restarts it, off with threshold OFF and in the scan, 59.98 s and 1.5 s stalls counted in full.
3. `pa_off` at every latch reason (3). The timer test now asserts PA off at 60 s (it asserted the old gap).
4. Bias (4): `Board_SetPaBiasValue` returns when `hdac.Instance` is NULL, under `PMR171_BOARD`. DAC1 not started. Host test: none (fork code).
5. Step-down held (6): `txpr_step` gives the lowest level each tick it differs while `power_min`, the user's level (`ts.power_temp` when tune set its own) at the first unkeyed tick. Test `test_step_held`.
6. Low power (7): reflected at or above forward reads `swr_max` above 0.08 W forward (the stock keeps the last SWR while reflected is 0.5 W or less); an SWR under 1 or NaN goes on as NaN (the stock reads 1.0). The meters glue clamps to 1.0 only for `swrm.vswr` (bar, UHSDR); `txpr` gets the raw value. The test that asserted "kept under 0.5 W" now asserts `swr_max`; new: equal at low power, NaN kept, under 1 is NaN. A null-offset reflected reading gives 0 W (`power_from_adc`), so SWR 1.0: it can't be told from a match, left as is.
7. VSWR on an old store (5): new id `EEPROM_PMR171_SWR_STEP` 439, `EEPROM_FIRST_UNUSED` 440; after the entries load, `txpr_swr_step` sets 426 from 1 to 3 once and marks 439 done. Test `test_swr_step` (old store, OFF afterwards stays, fresh store, a set value).
8. bus-fixes (10): the EEPROM check's Python runs `nm` with `check=True`, reads `objdump`'s exit code, and fails on an empty `nm` or debug-info name set; tools can be swapped by `PMR171_CHECK_NM`/`PMR171_CHECK_OBJDUMP`; `eepromtail` runs it with a failing `nm` (`false`) and an empty one (`true`): both fail check 2. `RadioManagement_SwitchTxRx` returns at its entry when IPSR is non-zero. `pmr171_codec_restarts_lost` counts restarts given up after 100 tries, shown as "N lost" on the codec's info line (Audio Codec Presence). DWT: `Pmr171Expander_Init` sets TRCENA, unlocks LAR and sets CYCCNTENA before its pin set-up and `expander_start`, the first bus use, and it is the first call in the board's PMR-171 init (`uhsdr_board.c:277`); a stopped counter shows as "stall" on the same line (read from code, not on the device).
9. Status text (8): not done (calls).

Before-fix tests: the new tests use the new fields and don't build at the base; the three changed assertions (TOT `!pa_off`, release at once, kept under 0.5 W) asserted the old behaviour.

## Defaults chosen
- Unkeyed, a still audio clock also refuses key-up (`NO TX: AUDIO CLOCK`).
- A main-loop stall over 250 ms while keyed trips `NO SWR READING` (fail safe).
- A given-up codec restart clears its owed state once counted.

## Checks (fork `ce76bcae`, here `05ce5a9`; firmware code unchanged since `97f119a`)
- `make -C firmware check test`: every suite ok (txprotect, meters included). `make -C firmware hamlib`: 33/33. pytest in `pmr171/`: 18 passed. panelsim: 5/5 scenes, 0 new warnings. pinmap: 84/85 (98.8%), IDR 4/4, pass.
- `both`: 5 and 38 warnings. `firmware-pmr171`: 37 warnings (as the base), layout, EEPROM (both checks, tail test, the new tool test) and pins ok. negtest: 5 pin problems. boot: 4 warnings, ok.

## Docs out of date
- `docs/reports/tx-protect.md` (latch until PTT release, the 10 ms sysclock tick, `pa_off` only on SWR), `docs/reports/adc-meters.md` (the SWR rules now depart from the stock's as in item 6).

## Device run would confirm
1. A CW text keyed into a trip (SWR or TOT) stays unkeyed until 500 ms after the text stops.
2. The SWR trip and the TX timer still fire; no false `NO SWR READING` or `AUDIO CLOCK` in normal TX, tune and CW.
3. The bias store no longer writes 0x1C (watch 0x0000001C over SWD across key-ups).
4. After an old image's save, VSWR-THRESHOLD reads 3 once; set OFF, saved, it stays OFF.

Next: the coordinator merges `tx-fixes` (fork first); item 9 (a timed, non-blocking status text) goes to a later job.
