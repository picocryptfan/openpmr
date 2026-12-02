# ui-diffs: the radio's screens against the mockup, after Q

Agent: pmr171-dev, Opus high (drawing code on the radio). Call budget 28, hard: about 4 for reading, 17 for pictures, fixes and tests, 2 for the checks, the last 5 for the report. Written 2 Dec 2026 01:41 UTC by the coordinator. Both repositories, no ARM builds (the coordinator builds the image), no device calls.

## Start

Worktree `/home/user/Work/pmr171-wt/ui-diffs`, branch `ui-diffs` in both repositories (from master 1be076d and fork 3512aa94, under the coordinator's merge check now). Read `docs/reports/pictures-q.md` (its lists and Next) and `docs/reports/rx-waterfall-3.md` Next.

## What to do

1. **Spectrum and waterfall pictures:** run `mockup-shot.js` and `compare.py` for the main, spectrum and waterfall scenes; look at each pair yourself and list what differs.
2. **Fix what's cheap on the radio** so it draws as the mockup: the JS8 key bar's text pairs ("MENU" then "hold: apps", as the main bar), the strip so the TX text never overprints the clock (on the radio and in the mockup), one red for the TX mark if the mockup's is right, and anything from item 1 that is a colour, a position or a text. Say what you left and why.
3. **Mockup and plan:** the mockup's JS8 sending view shows the AUTO mark for an automatic reply; a `js8tx` scene case with `autoreply` set; the Modes list added to `docs/screen-plan.md` as built.

If the budget runs short, the order is 2, 1, 3.

## Leave alone

The panel bus speed and `spibus.h`, the trace's drawing (just merged, waiting on a device read), the Spectrum panel rows, the store, `uhsdr_flash.c`, `MPU_Config`, the linker script, `firmware/txpolicy/`, the TX path and the JS8 and FT8 send code (drawing only), the MODE key. Never the serial EEPROM or flash sectors 0, 14 or 15. Commit nothing from `vendor/` or `swd/`, no PNGs. Any header with `<stdbool.h>` goes after UHSDR's headers.

## Checks

Only the tests your change touches, by name (the full suite runs in the coordinator's merge check): panelsim `check.py` all scenes pass (detached, `setsid -w nohup sh -c 'python3 -I tools/panelsim/check.py > $CLAUDE_JOB_DIR/tmp/uidiffs-check.log 2>&1' >/dev/null 2>&1 & echo $!`, waited with `timeout 590 tail --pid=<pid> -f /dev/null; tail -3 $CLAUDE_JOB_DIR/tmp/uidiffs-check.log`), and any host test of a file you change (`test_uikeys`, `test_mainview`, by its make target). Quote each test's own last line. Leave no process running when you hand back.

## Report

`docs/reports/ui-diffs.md`, at most 40 lines: what differs per picture, what you fixed with commits, what's left and why, Next. Branch `ui-diffs` pushed in both repositories. Hand back at most 5 lines.
