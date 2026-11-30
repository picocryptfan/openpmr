# boot-fixes: the rx-review's fix-before-release items, and no reset loop in the normal image

Agent: pmr171-dev, Opus high (fault and flash code that runs on the radio). Call budget 45, hard: about 8 for reading, 22 for code and tests, 7 for builds, the last 8 for docs and the report. Items are in priority order: if calls run short, the last ones go undone. Written 30 Nov 2026 06:15 UTC by the coordinator. Building lane, both repositories.

## Why

`docs/reports/rx-review.md` found the receive-only image safe to flash, with items to fix before a release: the flash program call has no bank-swap check, two boot stages are coarse, three fault handlers record nothing, and each check has a miss. `docs/reports/rx-boot.md` § Watchdog: the normal image starts the IWDG on a fault, and if a system reset doesn't stop it (it shouldn't, on this part), the image restarts every 0.5 s until a power cycle.

## Read only

- `docs/reports/rx-review.md` (all, 38 lines) and `docs/reports/rx-boot.md` § Watchdog and § Stages.
- The fork: `drivers/pmr171/pmr171_fault.[ch]`, the fault entries in `stm32h7xx_it.c`, `Flash_Erase` and `Flash_Program` (the flash guard), `main()`'s boot stages, UHSDR's BusFault probe (`uhsdr_board.c` near 519-529).
- `tools/swd/run.py` (the `heartbeat` row only; search), `tools/check-pmr171-layout.sh`, `web/link.js` (the refusal codes; search).

## What to do

1. **No reset loop.** The normal image must not restart over and over after one fault. Either it refreshes the IWDG once it finds it running after a reset (say how it finds out), or the fault path stops starting it; keep whatever made the fault path safe (TX off first). Say which and why in the report. Host tests for any pure part.
2. **Flash_Program** refuses with the banks swapped, as `Flash_Erase` does. A test on the guard's host build if it has one.
3. **Stages:** a stage just before `ConfigStorage_Init`, and `0x10` split so a stall says HAL, clocks or peripherals. `heartbeat` decodes the new stages (tests on the stand-in). When the counter has stopped, `heartbeat` also reads the PC and `DHCSR` (read only, halting only if it already does).
4. **Fault records:** NMI, the default IRQ handler, and a BusFault outside UHSDR's probe window fill the fault record; inside the window the probe works as before. The record's first words are written before anything uses the stack, so a bad MSP still leaves a marker.
5. **Link code 14:** `web/link.js` names refusal 14 "receive-only image", with a test in `web/test`.
6. **The layout check's miss:** only `Flash_Erase` and `Flash_Program` call the HAL's flash erase and program functions in the linked image, checked from the ELF (tools/pinmap's disassembly or `objdump`). A negative test case shows it catches a direct call.
7. **Report** `docs/reports/boot-fixes.md`, at most 50 lines: each item with its tests and commits, the warnings, what's untested until a device run, Next.

## Leave alone

- No device calls: no `openocd`, no runner commands against the probe.
- No config ids. No change to the TX check, the TX refusal of `-DPMR171_RX_ONLY`, or the flash rows' write paths.
- `settings-link` is running in the fork's menu, keys, CAT glue and protocol glue: keep out of those files.

## Checks

On the final commits:
- `make -C firmware check test`; `~/Work/.venv/bin/python -m pytest -q tools/swd`; `node --test web/test` (or the runner `web/test` uses).
- `tools/build-uhsdr.sh firmware-pmr171`, then `firmware-pmr171-rx`, then `firmware-pmr171-negtest`, one at a time. Before each build, run `p=$(pgrep -o -f '^[^ ]*bash [^ ]*build-uhsdr\.sh') && timeout 1500 tail --pid=$p -f /dev/null`. The warning counts stay 37, or the report names each new one.

## Done when

Branch `boot-fixes` is pushed in both repositories, with the checks passing: worktree `~/Work/pmr171-wt/boot-fixes` from local `master` (`94dea36` or later), the fork's at `~/Work/pmr171-wt/boot-fixes/uhsdr` from local `pmr171` (`453eb17f` or later). Hand back at most 10 lines.

## After

The coordinator merges, then an Opus xhigh read of the fault and flash changes before the normal image is flashed.
