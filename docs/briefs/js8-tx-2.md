# js8-tx-2: JS8 sending, the glue that keys the radio and the screen

Agent: pmr171-dev, Opus high (code on the TX path). Call budget 38, hard: about 5 for reading, 23 for code, tests and pictures, 5 for the checks, the last 5 for the report. Written 2 Dec 2026 by the coordinator. Both repositories, no ARM builds (the coordinator builds the image), no device calls. Others working beside you: `flash-room` (linker script, layout check), `mode-key` (MODE key, mode list, `firmware/uikeys`, `uimodes`, `ui_driver.c`'s mode action) and, if still running, `store-13` (`uhsdr_flash.c`, `MPU_Config`). Leave their files alone.

## Start

Your branch starts from `js8-tx` in both repositories (main a2e0b05; fork `js8-tx`, which is `81c15147` with the bool-order fix). Read `docs/reports/js8-tx.md` first: its Next is your plan.

## Read only

`js8-tx.md`, `docs/briefs/js8-tx.md` (the rules: the TX check decides, the stops, the watchdog, nothing retried), `ft8-tx.md` items 2-5. In the fork, by function: `pmr171_js8_glue.[ch]`, the send half of `pmr171_ft8_glue.c` (`send_tick`, `Pmr171Ft8_Holding`, `Pmr171Ft8_TxAudio`), JS8_LIST's handling in `pmr171_oproto_glue.c`. `firmware/js8/js8_run.h`. `pmr171_js8_ui.c` and the mockup's JS8 view (by name) for item 3.

## What to do

1. **Glue:** as `js8-tx.md`'s Next says: `js8_run` ticked from `Pmr171Js8_Run`; holding true while it's keyed; the TX audio through `js8_tx_fill`; key-up only through `RadioManagement_Request_TxOn()` when `RadioManagement_IsTxDisabled()` is false; JS8_SEND and JS8_TX in the link glue, ERROR 14 and no cap bit 18 under `PMR171_RX_ONLY` (no send code linked there: check with the rx image's symbol list once the coordinator builds it, and say what to look for). A host glue test as `test_vox_glue_rx` and FT8's do, if one exists for FT8's send; else say why not.
2. **Automatic replies:** from `js8_station_heard` when idle, only while the setting is on (off by default) and the link is up, flag 0x01, the same rules and stops.
3. **Screen:** the JS8 view shows the TX state (a mark and the text on the air in the strip, frame n of m), mockup first, then `pmr171_js8_ui.c`; the panelsim `js8` scene gains a sending case. No send keys on the radio.
4. **Size:** the JSC encode question in `js8-tx.md`: say whether sending pulls in more tables than receive already links, and how many bytes on ARM by estimate.

## Leave alone

`firmware/txpolicy/` and the TX check, how FT8 sends (its tests unchanged and passing), the store, `uhsdr_flash.c`, `MPU_Config`, the linker script, the MODE key and mode list. `firmware/third_party/js8call` unchanged. No key-up, no device calls. Never the serial EEPROM or flash sectors 0, 14 or 15. Commit nothing from `vendor/` or `swd/`, no PNGs. Any header with `<stdbool.h>` goes after UHSDR's headers (`tools/check-boolorder.py`).

## Checks

On the final commits: `test_js8run`, pytest in `pmr171/`, `timeout 300 node --test web/test/`, panelsim `check.py` (detached, waited with `timeout 590 tail --pid`), and detached, `setsid -w nohup sh -c 'make -s -C firmware check test > $CLAUDE_JOB_DIR/tmp/js8tx2-checks.log 2>&1' >/dev/null 2>&1 & echo $!`, waited in one call with `timeout 590 tail --pid=<pid> -f /dev/null; tail -3 $CLAUDE_JOB_DIR/tmp/js8tx2-checks.log` (allow two waits). A check still running at your budget's end is a gap: stop starting new work in time to see it finish.

## Report

Add to `docs/reports/js8-tx.md` (at most 45 lines in all): each item with commits and tests, the size, the device run updated, Next. Branch `js8-tx` pushed in both repositories (keep the name). Hand back at most 5 lines.
