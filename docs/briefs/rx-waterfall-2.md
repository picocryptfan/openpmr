# rx-waterfall-2: a faster screen bus for the waterfall, the trace and the Spectrum panel

Agent: pmr171-dev, Opus high (the panel's bus is shared with the receiver chip and the NOR flash). Call budget 36, hard: about 6 for reading, 20 for code, tests and pictures, 5 for the checks, the last 5 for the report. Written 2 Dec 2026 00:33 UTC by the coordinator. Both repositories, no ARM builds (the coordinator builds the image), no device calls. `js8-tx-2` works beside you on the JS8 send glue and `pmr171_js8_ui.c`: leave those alone.

## Start

Worktree `/home/user/Work/pmr171-wt/rx-waterfall-2`, branch `rx-waterfall-2` in both repositories (main b0497a5, fork 26db83c8: image P's code, under the coordinator's merge check now).

## Why

The owner, 1 Dec 2026: the spectrum and waterfall are "laggy and low resolution". Image O draws 6.9 lines a second (3.3 before). `docs/reports/rx-waterfall.md` found the cap: each new line rewrites the 320 x 120 area, 77 ms at SPI2's 8 MHz (pll3_p 64 MHz / 8), so about 11 lines a second at best. The panel is an ST7789V (`docs/hardware-reference.md`), whose serial write cycle allows far more than 8 MHz.

## Read only

`docs/reports/rx-waterfall.md` (all), `rx-panel-dma.md`, `diag-dma.md`, `rx-spectrum.md` Next 2, `docs/briefs/rx-waterfall.md` items 4-5. In the fork, by function: where SPI2's prescaler is set for each user (the panel, the BK4819 if it is on SPI2, the NOR flash, touch), the panel DMA start and wait, `MX_SPI2_Init`, `DMA1_Stream4` and its interrupt.

## What to do

1. **A faster panel bus:** panel transfers at 16 MHz or more (your choice from the ST7789V's write cycle and the board's wiring; say why), with the prescaler changed only around panel transfers and every other SPI2 user kept at its own speed, set before its own transfers. List each SPI2 user, its speed before and after, and where it is set. A panel write never overlaps another user's transfer (say what guarantees it). If the screen garbles at the new speed it must be recoverable without a reflash: say how (a SET row, a key held at power-on, or the link), default the fast speed. Host tests where the logic is testable.
2. **DMA1_Stream4's interrupt:** STATUS lists "DMA1_Stream4_IRQn with no handler". Say whether it is ever enabled; if it can be, give it a handler or keep it masked, so a stray request can't hang the radio in the default handler.
3. **The trace and the panel:** the rx-waterfall brief's items 4 (the trace's smooth edges and centre line, as the mockup's `drawSpec`) and 5 (the Spectrum panel's rows drive the settings and lose their ` *` mark).
4. **Resolution:** say what sets the waterfall's and trace's resolution today (FFT size, bins per pixel, span, colour steps) and fix what's cheap.
5. **Pictures and plan:** panelsim `check.py` (detached, waited with `timeout 590 tail --pid`); a plan in `docs/device-runs.md` under "Plan: rx-waterfall-2": a `diag` read after the flash (lines a second, panel DMA runs, fallbacks, timeouts), and what the owner looks at.

If the budget runs short, the order is 1, 2, 3, 4.

## Leave alone

The store, `uhsdr_flash.c`, `MPU_Config`, the linker script, `firmware/txpolicy/`, the TX path, the JS8 and FT8 send code, the MODE key. Never the serial EEPROM or flash sectors 0, 14 or 15. Commit nothing from `vendor/` or `swd/`, no PNGs. Any header with `<stdbool.h>` goes after UHSDR's headers (`tools/check-boolorder.py`).

## Checks

On the final commits: panelsim `check.py` all scenes pass; detached, `setsid -w nohup sh -c 'make -s -C firmware check test > $CLAUDE_JOB_DIR/tmp/wf2-checks.log 2>&1' >/dev/null 2>&1 & echo $!`, waited in one call with `timeout 590 tail --pid=<pid> -f /dev/null; tail -3 $CLAUDE_JOB_DIR/tmp/wf2-checks.log` (allow two waits). A check still running at your budget's end is a gap: stop starting new work in time to see it finish.

## Report

`docs/reports/rx-waterfall-2.md`, at most 35 lines: each item with commits and tests, the SPI2 users table, the expected lines a second, Next. Branch `rx-waterfall-2` pushed in both repositories. Hand back at most 5 lines.
