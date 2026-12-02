# js8-tx-4: tests for the send glue, and JS8 sending from the phone or laptop

Agent: pmr171-dev, Opus high (the TX path and the link). Call budget 34, hard: about 5 for reading, 21 for code and tests, 3 for the checks, the last 5 for the report. Written 2 Dec 2026 01:33 UTC by the coordinator. Both repositories, no ARM builds (the coordinator builds the image), no device calls, no key-up. `rx-waterfall-3` works beside you on `ui_spectrum.c` and the Spectrum panel: leave those alone.

## Start

Worktree `/home/user/Work/pmr171-wt/js8-tx-4`, branch `js8-tx-4` in both repositories (from master and `pmr171`, which hold js8-tx merged). Read `docs/reports/js8-tx.md` (all; its Next is your plan), `docs/briefs/js8-tx.md` (the rules: the TX check decides, the stops, the watchdog, nothing retried).

## What to do

1. **Host glue tests** for the FT8 and JS8 send glue (`pmr171_ft8_glue.c`'s send half, `pmr171_js8_glue.c`), built the way `test_vox_glue_rx` builds its glue: a stop unkeys at once; nothing keys while `RadioManagement_IsTxDisabled()` is true; the watchdog unkeys; nothing is retried after a refusal; automatic replies only with the setting on and the link up; the receive-only build refuses JS8_SEND with ERROR 14 and has no cap bit 18. Fix any fault you find in the glue and say what it was.
2. **The web panel:** JS8 sending in `web/js8-ui.js` and `web/js8.js` over the link's JS8_SEND and JS8_TX (the codec is in `web/oproto.js`): a text box, send and stop, the TX state (frame n of m, the text on the air), the automatic-reply setting; the demo radio (`web/demo.js`) answers it; tests in `web/test/js8.test.js` or `send.test.js`. Stop is always one click and never waits on anything.

If the budget runs short, the order is 1, 2.

## Leave alone

`firmware/txpolicy/` and the TX check, how FT8 decides to send (its tests unchanged and passing), the store, `uhsdr_flash.c`, `MPU_Config`, the linker script, the panel bus, the MODE key. `firmware/third_party/js8call` unchanged. Never the serial EEPROM or flash sectors 0, 14 or 15. Commit nothing from `vendor/` or `swd/`, no PNGs. Any header with `<stdbool.h>` goes after UHSDR's headers.

## Checks

On the final commits: pytest in `pmr171/`, `timeout 300 node --test web/test/`, and detached, `setsid -w nohup sh -c 'make -s -C firmware check test > $CLAUDE_JOB_DIR/tmp/js8tx4-checks.log 2>&1' >/dev/null 2>&1 & echo $!`, waited in one call with `timeout 590 tail --pid=<pid> -f /dev/null; tail -3 $CLAUDE_JOB_DIR/tmp/js8tx4-checks.log` (allow two waits; no cap of your own on the run). Write the checks line only from the finished log. A check still running at your budget's end is a gap: stop starting new work in time to see it finish. Leave no process running when you hand back.

## Report

Add to `docs/reports/js8-tx.md` (at most 65 lines in all): each item with commits and tests, Next. Branch `js8-tx-4` pushed in both repositories. Hand back at most 5 lines.
