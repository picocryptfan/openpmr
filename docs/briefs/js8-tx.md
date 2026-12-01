# js8-tx: JS8 sending on the radio, through the TX check

Agent: pmr171-dev, Opus high (code on the TX path). Call budget 40, hard: about 7 for reading, 24 for code and tests, 4 for the checks, the last 5 for the report. Items in priority order. Written 1 Dec 2026 23:55 UTC by the coordinator. Both repositories, no ARM builds (the coordinator builds the images), no device calls. `store-13` runs beside you on `misc/v_eprom/uhsdr_flash.c` and the store tests: leave those alone.

## Why

The owner asked when JS8 will be in (1 Dec 2026). Receive, its screen, its link messages and the web panel are merged (`docs/reports/js8-rx.md`, `js8-screen.md`, `js8-link.md`, `js8-web.md`). Sending is next, as `ft8-tx` did it for FT8. The encoder exists: `js8_tx_prepare` and `js8_tx_fill` (`docs/reports/js8-host.md`, its glue paragraph).

## Start

Your branch starts from master `c8e1713` and fork `883d47a8` (the JS8 merges; the coordinator's merge check on them is running, so they may get a fix you'll merge later).

## Read only

`ft8-tx.md` (items 1-5, the stops and the device run), `js8-host.md` (glue, "What the protocol needs"), `js8-link.md`, `js8-screen.md`. `docs/protocol.md` (rows 0x95-0x9D, the next free types and cap bit). In the fork, by function: `pmr171_js8_glue.[ch]`, the send half of `pmr171_ft8_glue.c`. `firmware/ft8/fx_run.[ch]` and `firmware/js8/js8.h`. `pmr171_js8_ui.c` and the mockup's JS8 view (by name) only for item 4.

## What to do

1. **Sending:** JS8 keys up only as FT8 does: `RadioManagement_Request_TxOn()` only when `RadioManagement_IsTxDisabled()` is false, so the TX check (lock, range, SWR trip and every protection) decides. The same stops and their numbers, the same watchdog (id 524), the station from ids 525-532, no work on receive during TX, nothing retried after a stop. Reuse `fx_run` if it generalizes with FT8's tests unchanged and passing; else a `js8_run` with the same cases. A message longer than one frame goes out in consecutive slots of the submode; a stop ends it at once.
2. **What it sends:** a directed text (to a callsign, a group or @ALLCALL), the commands JS8Call sends by hand (SNR?, GRID?, INFO?, HEARING?, a heartbeat on request). Automatic replies to others' queries: a setting, off by default; when on, the same key-up rule and stops.
3. **Link:** JS8_SEND (client, control needed) and JS8_TX (radio: run, frame n of m, last stop, the text on the air, watchdog seconds), on the next free types; a cap bit for JS8 sending; the receive-only image refuses with ERROR 14 as FT8_SEND does (`PMR171_RX_ONLY`, no send code linked there). `protocol.md` rows, the C round-trip and bad-input tests, the Python codec with good and bad vectors. `web/oproto.js` gets the types too, so `node --test web/test/` passes (no web panel: that is a later job).
4. **Screen:** the JS8 view shows the TX state (a mark and the text on the air in the strip), mockup first, then `pmr171_js8_ui.c`; the panelsim `js8` scene gains a sending case. No send keys on the radio yet.

## Leave alone

`firmware/txpolicy/` and the TX check (used as is, not changed). How FT8 sends (shared code may move only with FT8's tests passing unchanged). The store, `uhsdr_flash.c`, `ui_spectrum.c`, the panel DMA. `firmware/third_party/js8call` unchanged. No key-up, no device calls. Never the serial EEPROM or flash sectors 0, 14 or 15. Commit nothing from `vendor/` or `swd/`, no PNGs.

## Checks

On the final commits: pytest in `pmr171/`; `timeout 300 node --test web/test/`; panelsim `check.py` (detached, waited with `timeout 590 tail --pid`); and detached, `setsid -w nohup sh -c 'make -s -C firmware check test > $CLAUDE_JOB_DIR/tmp/js8tx-checks.log 2>&1' >/dev/null 2>&1 & echo $!`, waited in one call with `timeout 590 tail --pid=<pid> -f /dev/null; tail -3 $CLAUDE_JOB_DIR/tmp/js8tx-checks.log` (the machine is loaded: allow two waits). The ARM compile is the coordinator's image build.

## Report

`docs/reports/js8-tx.md`, at most 35 lines: each item with commits and tests, the stops, a device run for the owner (dummy load first, as `ft8-tx.md`'s), Next. Branch `js8-tx` pushed in both repositories. Hand back at most 5 lines.
