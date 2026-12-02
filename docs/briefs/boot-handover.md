# boot-handover: what the stock bootloader leaves on, and the two start-up failures

Agent: pmr171-dev, Opus high (start-up code, clocks and the flash store). Call budget 30, hard: about 8 for reading, 14 for the audit, fixes and tests, 3 for the checks, the last 5 for the report. Written 2 Dec 2026 02:50 UTC by the coordinator. Both repositories, no ARM builds (the coordinator builds), no device calls.

## Start

Worktree `/home/user/Work/pmr171-wt/boot-fix`, branch `boot-fix` in both repositories (main 5f8207e, fork 1572de61). Keep committing there. The image of fork 1572de61 is built as R3 (`build/flash/rx-1572de61-m5f8207e-r3.elf` in the main tree) and not yet tested: the radio turned itself off after the restore that came before it.

## Why

Image R2 (fork 4e4103f4) starts on the radio, but two things fail, both seen over SWD on 2 Dec 2026:

- **The store, on the first start after a restore:** Flash_Init fails (0x0001), store error state 0x05: word 0 of sector 10 reads blank after 16384 or more reads and still wrong after a second issue. A minute later SWD reads our mark there. The next start fails on word 1; a start after a plain reset has no problems. Records `~/Work/pmr171-re/swd/runs/20261202T023307Z-diag-image-r2-store13.txt`, `…023310Z-flash-state.txt`. `docs/reports/store-13.md` ruled out the D-cache "from the code" only.
- **The waterfall, on starts that load settings:** panel DMA runs and the main loop runs (PC samples in CatDriver_HandleProtocol, UiDriver_TaskHandler_MainTasks, Pmr171Ft8_Tick), dim_ticks moves about 1500 a second, but waterfall lines stop at 12. On starts where the store failed it draws about 6 lines a second. Records `…T023534Z-diag-image-r2-wf1.txt` to `…T023720Z-…-wf4.txt`.
- **What the bootloader hands over:** at our reset vector the I- and D-cache and the MPU are on (CCR 0x60200, MPU_CTRL 5; region 0 at 0x60000000, region 1 at 0x30000000, RASR 0x03060021). The bootloader's jump is at 0x08003260-0x08003284 and 0x08002b3c (`docs/stock-firmware.md`). Our Reset_Handler copied `.data` and zeroed `.bss` with the D-cache on, and main's `SCB_EnableDCache` (this CMSIS: set/way invalidate, no clean) can drop those lines. The top ~16 KB of `.bss` holds UI variables (the FT8 list, `clock_shown`, `bar_ms`, `tick_ms`); `pmr171_store_state` is at 0x24000130 in `.data`. Fork 1572de61 turns both caches off at the reset vector: that is the coordinator's guess, not yet tested.

## What to do

1. **The handover list:** read the bootloader's code before its jump in the local stock backup (`~/Work/pmr171-re/swd/dump-*/flash_2M.bin`, sector 0; disassemble locally with `arm-none-eabi-objdump -b binary -m arm -M force-thumb`). List what it leaves on: caches and MPU, VTOR, PRIMASK and NVIC enables and pendings, SysTick, clocks (PLLs, the SYSCLK source, the voltage scale), FLASH_ACR latency and programming delay, the flash bank 2 control and status registers, peripherals it used (SPI2, DMA streams, timers, GPIO), IWDG, the RAM it uses. For each: does our start-up (Reset_Handler, `SystemInit`, `main` up to the first store call, `SystemClock_Config`, `HAL_Init`) put it back, and could it matter. HAL_RCC_OscConfig refusing to change a PLL that is the system clock is one to check.
2. **The two failures:** for each, the mechanism that fits all the evidence above, with addresses from the R2 ELF (`build/flash/rx-4e4103f4-m5f8207e-r2.elf` in the main tree): which variables sit in the lines the invalidate could drop, or what else explains the first start failing and the plain reset not. Say whether fork 1572de61 is enough.
3. **Fixes:** in the fork's start-up code only, for what the list shows matters and is cheap: one small commit each, each one put back to its reset state as after a cold power-on. Host tests where the logic is testable; else say how the coordinator checks it over SWD.
4. **The device plan:** `docs/device-runs.md` under "Plan: boot-handover": the reads after the flash (which addresses, what each should show) that confirm or rule out each mechanism, on a start after a restore and a start after a plain reset.

If the budget runs short, the order is 2, 1, 4, 3.

## Leave alone

The store's write and read logic in `uhsdr_flash.c` (name any change it needs in Next), the linker script, `firmware/txpolicy/`, the TX path, the keys, the UI. Nothing that erases or writes flash; never the serial EEPROM or flash sectors 0, 14 or 15. The stock backup and your disassembly stay local: no stock bytes, listings or disassembly in commits; describe what the bootloader does in your own words. Commit nothing from `vendor/` or `swd/`. Any header with `<stdbool.h>` goes after UHSDR's headers.

## Checks

On the final commits: detached, `setsid -w nohup sh -c 'make -s -C firmware check test > $CLAUDE_JOB_DIR/tmp/boothandover-checks.log 2>&1' >/dev/null 2>&1 & echo $!`, waited in one call with `timeout 590 tail --pid=<pid> -f /dev/null; tail -3 $CLAUDE_JOB_DIR/tmp/boothandover-checks.log` (allow two waits). Write the checks line only from the finished log. Leave no process running when you hand back.

## Report

`docs/reports/boot-handover.md`, at most 50 lines: the handover list as a table (item, left by the bootloader, put back by us, matters), each failure's mechanism, each fix with its commit, the device plan's place, Next. Branch `boot-fix` pushed in both repositories. Hand back at most 5 lines.
