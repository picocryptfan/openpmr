# rx-waterfall-3: the trace's edges and centre line, the Spectrum panel's rows, the pictures

Agent: pmr171-dev, Opus high (drawing code on the radio). Call budget 30, hard: about 4 for reading, 18 for code, tests and pictures, 3 for the checks, the last 5 for the report. Written 2 Dec 2026 01:20 UTC by the coordinator. Both repositories, no ARM builds (the coordinator builds the image), no device calls. `pictures-q` works beside you on the panelsim scenes for the Modes list and JS8 sending and their `compare.py` entries: leave those scenes alone and expect a small merge in `compare.py`.

## Start

Worktree `/home/user/Work/pmr171-wt/rx-waterfall-3`, branch `rx-waterfall-3` in both repositories (from master and `pmr171`, which hold rx-waterfall-2's 32 MHz panel bus and panelsim's link fix). Read `docs/reports/rx-waterfall-2.md` (its sections 3 and Next) and `docs/briefs/rx-waterfall.md` items 4 and 5.

## What to do

1. **The trace** (`docs/reports/rx-spectrum.md` Next 2): smooth edges and the centre line as the mockup's `drawSpec` in `docs/screen-mockup.html` draws them, in `ui_spectrum.c` or the PMR-171 glue it calls. Keep the per-line cost low: say the trace's added write time per frame at 32 MHz by estimate.
2. **The Spectrum panel** (BW held): its rows drive the real settings (span, reference, range, speed, whatever rx-waterfall settled) and lose their ` *` mark; a host test where the row logic is testable.
3. **Pictures:** panelsim `check.py` (detached, waited with `timeout 590 tail --pid`), the spectrum and waterfall scenes against the mockup's (`mockup-shot.js`, `compare.py`); look at them yourself and list what differs.

If the budget runs short, the order is 1, 2, 3.

## Leave alone

The panel bus speed and `spibus.h` (just merged, waiting on a device read), the store, `uhsdr_flash.c`, `MPU_Config`, the linker script, `firmware/txpolicy/`, the TX path, the JS8 and FT8 code, the MODE key and the mode list. Never the serial EEPROM or flash sectors 0, 14 or 15. Commit nothing from `vendor/` or `swd/`, no PNGs. Any header with `<stdbool.h>` goes after UHSDR's headers.

## Checks

On the final commits: panelsim `check.py` all scenes pass; detached, `setsid -w nohup sh -c 'make -s -C firmware check test > $CLAUDE_JOB_DIR/tmp/wf3-checks.log 2>&1' >/dev/null 2>&1 & echo $!`, waited in one call with `timeout 590 tail --pid=<pid> -f /dev/null; tail -3 $CLAUDE_JOB_DIR/tmp/wf3-checks.log` (allow two waits; no cap of your own on the run). Write the checks line only from the finished log. A check still running at your budget's end is a gap: stop starting new work in time to see it finish. Leave no process running when you hand back.

## Report

`docs/reports/rx-waterfall-3.md`, at most 35 lines: each item with commits and tests, what still differs from the mockup, Next. Branch `rx-waterfall-3` pushed in both repositories. Hand back at most 5 lines.
