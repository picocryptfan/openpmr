# meter-glue-tests: glue tests for #163, and a retried start-up temperature read

Branch `meter-glue-tests`, stacked on `meter-reads` (#163) at 7ea70c92. Aram's review of #163, smaller points 3 to 5.
Code commit: aaf4a6d4. No radio.

## Point 3: the glue now has a test

`firmware/test/test_meters_glue.c` includes the real `pmr171_meters_glue.c` and `pmr171_txprotect_glue.c` whole,
over the real `meters.c` and `txprotect.c`. UHSDR's side (the HAL's ADC and DAC, `ts`, `swrm`, `pwmt`, the radio
management calls) is a stand-in in `firmware/test/mtrglue_stub/`. The eepromcal, tuner, sweep and carrier calls are
stubs in the test file. Makefile target `build/test_meters_glue`, run by `make test` (skipped when the glue isn't there).

| Line under test | Test | With the line removed |
|---|---|---|
| `meters_key` in `Pmr171Meters_UpdatePowerAndVSWR` | 3 receive reads in the window, then TX: the first TX result comes at TX read 5 and equals 5 TX reads in a separate state | fails: result at TX read 2 |
| `Pmr171Meters_PwrRestart` (its body) | 3 reads of the point before, restart, 5 reads: result at read 5, this point's reads only | fails: result at read 2 |
| the lifted hold (`&& !Pmr171Meters_PwrFailing()` on `.swr_scan`) | keyed through `Pmr171TxProtect_KeyUp`/`_Tick` with good reads 1 s, then failing forward and reflected reads: plain TX, sweep keyed, and tune held each unkey with "NO TX: NO SWR READING" within 31 ticks | fails: sweep and tune never unkey in 1000 ticks |
| the start-up row (`Pmr171Meters_StartupTempRow`) | five cases of NTC reads, below | the retry reverted to #163's loop: fails 2 cases; the `meters_feed_adc1` line removed: the build fails (unused variables), so a test isn't reached |

How checked: `mutate.py` (job folder, not committed) copied the two glue files, removed each line in turn, built
`build/test_meters_glue` from the copy (`make -B MTRG_SRC=... TXPRG_SRC=...`) and ran it; the unchanged copy passes.

Not covered: the `Pmr171Meters_PwrRestart()` call in `pmr171_swrsweep_glue.c` (the sweep glue). #166 (`sweep-settle`)
changes that file and the brief keeps this job out of it, so the call site is left for #166 or after it merges.

## Point 4: a failed start-up read is read again

`Pmr171Meters_StartupTempRow` now reads up to `METERS_TEMP_FIRST + METERS_ADC1_FAIL_RUN - 1` = 7 battery and NTC
pairs, and stops as soon as the row is decided (`temp_tried`): at 4 good pairs (as before, 4 reads when none fail) or
at the 4th failed pair, which ends it "failed" by the running meters' own rule. The 5-read power average, the 0xFFFF
drop, the trips and their counts are unchanged.

| NTC reads failing | Row | NTC reads |
|---|---|---|
| none | ok | 4 |
| 1 (on #163: "not read", the fan on) | ok | 5 |
| 3 | ok | 7 |
| 4 | failed | 4 |
| all | failed | 4 |

Brief vs code: the brief says a sensor that keeps failing "still shows not read". On #163 it already shows "failed"
(4 failures set `temp_tried` through `meters_feed_adc1`), and it still does. Either text is not "ok", so the row is
red and `UiDriver_StartUpScreenFinish` starts the fan, as before.

Start-up time: each read polls at most 10 ms (`HAL_ADC_PollForConversion(h, 10)`), so the worst case grows from 8
reads (about 80 ms) to 14 reads (about 140 ms) of polling, inside a start-up screen that holds 10 s or 15 s
(`hold_time` in `ui_driver.c`). No radio timing was measured.

## Point 5, owed

The FM loop's first read after the switch to TX can come before the RF is fully up. A radio check: watch it on the
scope when 10 m FM is next measured. Not done here (no radio).

## Tests on aaf4a6d4

test_meters_glue ok (0 failed), test_meters ok (0 failures), test_txprotect ok (0 failed). No full suite.

## Builds

On aaf4a6d4 through `tools/build-uhsdr.sh` (no merge check running): `firmware-pmr171` rc=0, 131 s, 36 warnings,
0 errors. `firmware-pmr171-rx` is owed: it waited on the build lock (another build held it), so this job stopped it
(process group checked empty) rather than leave it queued.

## meter-reads merged in, with master (meter-sync, 21 Dec 2026)
- ced37c4d merges origin/meter-reads f5ec228e, which holds master a299ea5f. One conflict: the `test:` line of `firmware/Makefile`, kept as the union (master's `$(CATPG_T)` and `build/test_keyerapp`, this branch's `$(MTRG_T)`).
- test_meters_glue then needed three changes for master's glue, none to its checks: stubs for `RadioManagement_PowerStepSet` (fix-134-1's lowest step, 0: no step set) and `Pmr171TxRefuse_Trip` (trip-push), and its reference watts now `shown_w`, since master's meters glue (meter-fit) puts the shown watts in `swrm.fwd_pwr`. Before that change two checks failed (the first TX result and the sweep restart, 19.903 against 3.369 W and 5.458 against 1.106 W): the reference, not the glue.
- test_meters_glue: 0 failed, run on the tree committed unchanged as ced37c4d (run just before the commit). No firmware build.

## Next

The coordinator: run `firmware-pmr171-rx` (or let the merge check do it), then review this draft pull request
(base `meter-reads`). The sweep glue's `Pmr171Meters_PwrRestart()` call site wants a test once #166 merges.
