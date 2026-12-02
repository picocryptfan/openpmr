# js8-tx-3: JS8 sending fits flash bank 1

Agent: pmr171-dev, Opus high (flash layout and the TX path). Call budget 26, hard: about 4 for reading, 14 for the merge, code and tests, 3 for the checks, the last 5 for the report. Written 2 Dec 2026 00:34 UTC by the coordinator. Both repositories, no ARM builds (the coordinator builds the image), no device calls. `rx-waterfall-2` works beside you on the panel bus, `ui_spectrum.c` and the Spectrum panel: leave those alone.

## Start

The js8-tx worktree, `/home/user/Work/pmr171-wt/js8-tx`, branch `js8-tx` in both repositories (main a219c3c, fork 9e34e985). Read `docs/reports/js8-tx.md` and `docs/reports/flash-room.md` first.

## Why

js8-tx-2 estimates sending adds about 47 KB on ARM, most of it `js8_jsc_sorted` (`firmware/js8/js8_tables.h`, `uint32_t`, about 43 KB). flash-room's full image on its own branch had 91 KB free in bank 1, and its layout check 5 fails below 64 KB, so JS8 sending would push the full image under that line. flash-room's `.bank2_ro` section (sectors 8-9, read-only data read only from the main loop) is already merged on master.

## What to do

1. **Merge** `origin/flash-room` into `js8-tx` in both repositories (merge commits; flash-room is already in master, so this adds nothing new to it). Say any conflicts and how you resolved them.
2. **The table:** `js8_jsc_sorted` as `uint16_t` if every index fits (say the largest), then into `.bank2_ro` as the JS8 word tables are, if it's only read from the main loop: say where the send runs (the FT8 tick: main loop or interrupt) so layout check 5's interrupt rule holds. Encode and decode results unchanged: the js8 host tests and test vectors pass as before.
3. **Tests:** a host test for the send glue if it costs few calls (a stop unkeys at once; nothing keys when `RadioManagement_IsTxDisabled()` is true; the receive-only build refuses with ERROR 14), else say why not. A `compare.py` entry for the `js8tx` scene.
4. **Size:** your estimate of bank 1 and sectors 8-9 for the full and rx images after this.

## Leave alone

`firmware/txpolicy/` and the TX check, how FT8 sends (its tests unchanged and passing), the store, `uhsdr_flash.c`, `MPU_Config`, the MODE key. The linker script only to place the table in `.bank2_ro` as flash-room's rule says. `firmware/third_party/js8call` unchanged. No key-up. Never the serial EEPROM or flash sectors 0, 14 or 15. Commit nothing from `vendor/` or `swd/`, no PNGs. Any header with `<stdbool.h>` goes after UHSDR's headers.

## Checks

On the final commits: `tools/layout-negtest/bank2-negtest.sh`, pytest in `pmr171/`, `timeout 300 node --test web/test/`, panelsim `check.py` (detached, waited with `timeout 590 tail --pid`), and detached, `setsid -w nohup sh -c 'make -s -C firmware check test > $CLAUDE_JOB_DIR/tmp/js8tx3-checks.log 2>&1' >/dev/null 2>&1 & echo $!`, waited in one call with `timeout 590 tail --pid=<pid> -f /dev/null; tail -3 $CLAUDE_JOB_DIR/tmp/js8tx3-checks.log` (allow two waits). A check still running at your budget's end is a gap.

## Report

Add to `docs/reports/js8-tx.md` (at most 55 lines in all): each item with commits and tests, the size estimate, Next. Branch `js8-tx` pushed in both repositories. Hand back at most 5 lines.
