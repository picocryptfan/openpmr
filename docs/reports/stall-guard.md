# Stall guard (issue #152)

21 Dec 2026, branch `stall-guard`, from master 1e030df4. Brief: `stall-guard`. No radio.

## What it does

Every TX protection runs in the main loop's 10 ms block, so a main loop held up while keyed stayed on air until the IWDG, about 32 s. Now:

- Each main loop pass marks the guard: `Pmr171Hb_Loop` (already called once a pass, `uhsdr_main.c:532`) sets the count to 0.
- SysTick (1 ms) calls `Pmr171Stall_Tick(frame, Pmr171TxSwitch_Keyed())`. Not keyed: the count goes to 0. Keyed: it counts up, and at `PMR171_STALL_MS` (1000, `pmr171_fault.h`) it writes the fault record and calls `Pmr171Fault_Reset`: the IWDG at about 0.5 s, TX off, the stretch to 32 s, the reset.
- The record (`run.py heartbeat`): marker 0xFA17FA17, CFSR, HFSR and BFAR 0, IPSR 15, and the stacked PC and LR of the code SysTick interrupted, read after TX is off as for a fault.
- `SysTick_Handler` is now a naked entry (in the fault entries' block of `stm32h7xx_it.c`) that passes the stacked frame (MSP or PSP, from EXC_RETURN bit 2) to the old body, renamed `Pmr171_SysTickC`. The bootloader build keeps the plain handler.
- `run.py` names exception 15 "SysTick: the stall guard, a keyed main loop held up (issue #152)".
- CODEOWNERS lists `pmr171_fault.c`, `pmr171_fault.h` and `stm32h7xx_it.c` (answer 4).

## Commits

- 72716815: the guard, the keyed read, the SysTick entry, the run.py name and the tests.
- fb5b0619: CODEOWNERS.

## Keyed (answer 5)

`Pmr171TxSwitch_Keyed()` reads the TX switch's own latch (`latch.keyed`, `pmr171_txswitch_glue.c`), not `ts.txrx_mode`. Line numbers at 1e030df4:

- Set by `Pmr171TxSwitch_KeyOps` (`radio_management.c:1687`) before its steps run, so before PB1 or PA9 goes high, before the drive DACs (step 10, `:1793`) and before `ts.txrx_mode` turns TX (`:1830`). A `__DSB()` after the latch write keeps the store ahead of the steps; the read is volatile.
- Cleared by `Pmr171TxSwitch_UnkeyOps` (`:1775`), which clears the latch and then hands back the unkey's steps. A stall inside the unkey's own steps (expander and tuner latch writes) is not counted by the guard; the IWDG still covers it. Whether those steps can hang was not checked.

## The audio-clock trip (20 Dec note on #152)

Covered. The trip's PA off (`pmr171_txprotect_glue.c:111-120`) does not touch the latch. Its unkey calls `RadioManagement_SwitchTxRx(TRX_MODE_RX, false)` (`:136`), or `RadioManagement_Tune(false)`, which calls it too (`radio_management.c:813`). That waits at `radio_management.c:1765` on the count only the stopped I2S callback lowers, before `UnkeyOps` at `:1775`, so keyed stays 1, the main loop makes no pass, and the guard resets the radio 1 s later.

Not covered: the key-up side's wait (`:1672`) runs before `KeyOps` (`:1687`), so keyed is still 0 there; PB1 and PA9 have not moved and the bias was cut at `:1660`. The 32 s IWDG still covers it.

## Limits

- SysTick runs at priority 0 (`main.c:366`, `TICK_INT_PRIORITY` 0), as do the DMA streams (`dma.c:75-87`). A stall in a priority-0 handler or with interrupts off is not seen; the IWDG covers those (as the 19 Dec answers said).
- The threshold is a starting value (answer 2): it ships only once the longest keyed main-loop pass is measured (#151, Aram's side). Averages so far (21 Dec, group) are 24,200 passes a second in TX with the USB tone and 28,400 in TX FM; the longest single pass is not measured. A keyed pass of 1 s or more would reset the radio. Not searched for in full: blocking waits in keyed paths (`HAL_Delay` in `pmr171_txcarrier_glue.c:190` and `:212`, and others).
- Receive: each ms SysTick runs four more instructions and the two calls; each main loop pass one more store. Nothing else changes.

## Defaults chosen

- CFSR, HFSR and BFAR are written as 0 in a stall record (no fault status); IPSR is read with `__get_IPSR()`, 15 in SysTick.
- The count is the number of SysTicks since the last pass, so the trip is at the 1000th keyed SysTick with no pass.

## Tests (on 72716815)

- `firmware/test/test_fault.c`: 8/8 passed (was 6/6). New: `t_stall` (receive never trips; a pass and an unkey each restart the count; the trip at exactly `PMR171_STALL_MS`; the record's IPSR, PC, LR and zeroed status; the IWDG started before TX off; TX off before the reset) and `t_stall_mark_in_loop` (`Pmr171Hb_Loop` calls `stall_mark`). Before the change the test did not build (no `Pmr171Stall_Tick`). The test now maps the heartbeat page at 0x20000000 as well.
- `tools/swd/test_run.py -k heartbeat`: 6 passed. New: `test_heartbeat_stall_named`; before the change `exc_text(15)` printed "15 unknown". The whole file did not finish in 200 s beside a merge check, so only the heartbeat tests were run.
- `firmware-pmr171` through `tools/build-uhsdr.sh`: see Build below.

## Build

Not built: `firmware-pmr171` is left to the coordinator.

- First run (13:47-14:05 UTC) waited 18 min for a merge check, then failed in the guard checks at `firmware/crypt/crypt.c:8: monocypher.h: No such file` (rc=2): the worktree had no submodules. That is the setup `tools/wt-new.sh` does; the worktree had skipped it. Submodules and the reference ELFs are now in place (`git submodule update --init`, as `docs/working.md` line 18).
- Second run (from 14:02 UTC) waited on the build lock (`flock -w 1500`), held by another build, for over 11 min. I stopped it by its process group at 14:14 UTC (checked: no process left), so nothing of this job waits on the lock.
- So the new code in `stm32h7xx_it.c` (the naked `SysTick_Handler`, `Pmr171_SysTickC`) and `pmr171_txswitch_glue.c` has not been compiled for the target yet. `pmr171_fault.c` is compiled on the host by the test.

## Docs out of date

- `docs/reports/watchdog.md` and any doc that says a stalled keyed main loop waits for the IWDG: not searched.

## Review fixes (stall-guard-2, review of 9b755204; code in 27e5230d)

1. Priority-0 hang (medium): fixed by the IWDG, not a timer. Nothing outranks priority 0 but the faults and NMI, so a timer above the SAI DMA and SPI2 needs those moved to 1 (`Src/dma.c:75-87`, `Src/spi.c:229`), and their timing can't be measured without the radio; it would still miss a hang with interrupts off. Instead `Pmr171Fault_WdgKeyed` (`pmr171_fault.c`) sets the reload to 156 at /256 (about 1.25 s at 32 kHz; the LSI's spread on this unit is not known) when the key-up's latch is set (`Pmr171TxSwitch_KeyOps`), and back to 0xFFF (about 32 s) after the unkey's steps. Same prescaler, only the reload changes. Costs: a hang there resets with no stall record (the IWDG writes none); TX off is the reset's (pins and DACs), so expander 2 bits 3 and 4 stay as they were until the boot; each key-up and unkey waits out an IWDG update (about 5 LSI periods); with lost ticks a keyed pass longer than 1.25 s of real time resets though the guard counted under 1 s. `Pmr171Fault_Reset` now waits out an update under way and refreshes after writing /4, else what a keyed 1.25 s had left would run at /4 (a few ms).
2. Pins before I2C (medium): `Pmr171TxProtect_PaOff` drops PB1 and PA9 right after the PA bias DAC, before the expander writes. It is the one TX-off of the trips and the faults (`FaultOff` and the trip branch both call it). Test: `test_txprotect` `test_paoff_pins_first` failed before it (line 996).
3. Keyed until the steps ran (low): `Pmr171TxSwitch_Keyed` reads its own flag, set with the latch and cleared by `Pmr171TxSwitch_Ran` at `Pmr171TxSwitch_Run`'s end once `UnkeyOps` built the unkey; the latch itself still clears when the steps are built, as other callers need. Test: `test_fault` `t_keyed_until_run` (from the glue's text: the glue isn't built on the host) failed before it (line 225).
4. POWER held with BAND+ (low): not a risk. `UiAction_BandPlusHold` (`ui_driver.c:7690-7702`) sits under `#if !defined(PMR171_BOARD)`, so it isn't built for the PMR-171. Not fixed; no issue needed for this radio.
5. SysTick entry never built: not settled here. A merge check (in `check-218`) held the machine past this job's budget, so `tools/build-uhsdr.sh firmware-pmr171` and the disassembly are left to the coordinator.

Tests on 27e5230d: fault 10/10, txprotect 0 failed, txrefuse glue 47 checks 0 failed, tune glue 0 failed, keyup_ops 0 failures. `t_wdg_keyed` covers fix 1 on the host stub.

## Arming tests (review-txprot, code in e2d9d99a)
- R2 arming: `t_keyed_until_run` now checks, from the sources, that `KeyOps` sets the guard's keyed and the keyed IWDG before its return, each `UnkeyOps` call (3: the refused key-up, the unkey, the carrier's end) sits inside a `Run`, `Pmr171_SysTickC` calls `Pmr171Stall_Tick(frame, Pmr171TxSwitch_Keyed())`, and `SysTick_Handler` branches to it. Each fails with its line removed: `guard_keyed = 1u` and `WdgKeyed(1)` at line 244, the SysTick call 273, the handler's branch 277, the carrier's unkey outside `Run` 261. In the host test rather than the Makefile, as `t_keyed_until_run` already was.
- R3 PC and LR: `Pmr171Stall_Tick` writes them from SysTick's own frame before `Reset`; `t_stall` checks them at TX off (failed before the fix, line 165). R3 `unkey_run`: not changed, as `UnkeyOps` returns before it when the latch is unkeyed and only `KeyOps` keys the latch, setting the guard with it. R3 stall count: more than a line or two, left.
- Tests on e2d9d99a: fault 10/10, txprotect 0 failed, txp glue all passed, txrefuse glue 47 checks 0 failed, tune glue 0 failed, keyup_ops 0 failures. TUNE with relay moves and a full SWR sweep timed against 1 s: owed, on the testing list.

## Next

- Run `tools/build-uhsdr.sh firmware-pmr171` in `~/Work/pmr171-wt/stall-guard` on the branch's head, give text, data and bss, and disassemble the SysTick vector, stub and body (review finding 5); put the result line in the pull request's Checks.
