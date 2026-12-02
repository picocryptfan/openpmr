# rx-waterfall-4: the waterfall stops after a few lines

Agent: pmr171-dev, Opus high (the panel shares SPI2 with the receiver chip and the NOR flash). Call budget 32, hard: about 6 for reading, 18 for the trace, the fix and tests, 3 for the checks, the last 5 for the report. Written 2 Dec 2026 03:05 UTC by the coordinator. Both repositories, no ARM builds (the coordinator builds), no device calls. `store-14` works beside you on the flash store: leave it alone.

## Start

Worktree `/home/user/Work/pmr171-wt/rx-waterfall-4`, branch `rx-waterfall-4` in both repositories (master 0ba1abc or later, fork `pmr171` c6e4d628). Read `docs/reports/rx-waterfall-2.md` and `rx-waterfall-3.md` first.

## Evidence (SWD, 2 Dec 2026)

- Image O (before rx-waterfall-2 and -3) drew 6.9 lines a second, steadily. Image R2 drew about 6 a second on starts where the store failed and stopped at 12 lines on starts that loaded settings. Image R3 (`build/flash/rx-1572de61-m5f8207e-r3.elf` in the coordinator's tree, symbols from it) stopped at 23 lines on its first start and at 13 after a plain reset; the store failed on both. Records `~/Work/pmr171-re/swd/runs/20261202T0251*-diag-image-r3-*` and `…0252*` (the `wf4` one has the full summary).
- While stopped: panel DMA runs don't move, but panel commands (about 150 a second, RAMWR rising) and bytes still go out by CPU writes; power-key polls 100 a second (the main loop runs), the audio interrupt 1500 a second, no fallbacks, timeouts or SPI2 failures.
- Registers read live at 02:58 UTC, R3 stopped: DMA1 stream 4 CR 0x440 (not enabled, TC interrupt off, memory to peripheral), NDTR 0, LISR and HISR 0; DMAMUX1 channel 4 = SPI2_TX; SPI2 CR1 0x1000 (SPE off), CR2 TSIZE 1, CFG1 0x7 (/2, TXDMAEN off), SR 0x10002; DMA1_Stream4's interrupt masked. So the DMA is idle with its flags cleared, not mid-transfer: something in software no longer starts a line.

## What to do

1. **The trace:** every condition between a new spectrum frame and a waterfall line's DMA start (frame ready, timers such as `bar_ms` and `tick_ms`, the SPI2 bus lock and its owners, the panel's busy flag, the prescaler switch, a counter that can wrap), with each one's symbol and the value that blocks. Say which one fits all the evidence, including the run-to-run differences.
2. **A read list** for the coordinator: symbol, address in R3, and what each value means, readable without halting. Put it in `docs/device-runs.md` under "Plan: rx-waterfall-4".
3. **The fix:** the cause, with a host test that stalls without it. And whatever the cause, the line producer must not stall for good on one flag: a bounded wait that recovers and counts in the diag block (say which word).

## Leave alone

The store, `uhsdr_flash.c`, `MPU_Config`, the linker script, start-up code, `firmware/txpolicy/`, the TX path, the keys. Never the serial EEPROM or flash sectors 0, 14 or 15. Commit nothing from `vendor/` or `swd/`, no PNGs. Any header with `<stdbool.h>` goes after UHSDR's headers.

## Checks

On the final commits: panelsim `check.py` (detached, waited with `timeout 590 tail --pid`); detached, `setsid -w nohup sh -c 'make -s -C firmware check test > $CLAUDE_JOB_DIR/tmp/wf4-checks.log 2>&1' >/dev/null 2>&1 & echo $!`, waited in one call with `timeout 590 tail --pid=<pid> -f /dev/null; tail -3 $CLAUDE_JOB_DIR/tmp/wf4-checks.log` (allow two waits). Write the checks line only from the finished log. Leave no process running.

## Report

`docs/reports/rx-waterfall-4.md`, at most 40 lines: the cause and how sure, each commit with its tests, the read list's place, Next. Branch pushed in both repositories. Hand back at most 5 lines.
