# js8-link: JS8's link messages, shorter slices, and a slot cut by TX

Agent: pmr171-dev, Opus high (code that runs on the radio). Call budget 36, hard: about 5 for reading, 22 for code and tests, 4 for the checks, the last 5 for the report. Items in priority order. Written 1 Dec 2026 23:20 UTC by the coordinator. Both repositories, no ARM builds (the coordinator builds the image), no device calls. `js8-screen` runs beside you on a new `pmr171_js8_ui.c` and a few data calls in `pmr171_js8_glue.c`: leave the screen files alone.

## Why

`js8-rx` (report `docs/reports/js8-rx.md` on its branch, from its "Known gaps" to "Next") left the link messages undone, candidate slices that may run about 40 ms on the M7 (FT8's aim is about 20 ms), no cut for a slot that TX interrupts, and FT8_STATE and FT8_CTL that don't know JS8.

## Start

Your branch starts from `js8-rx` in both repositories.

## Read only

`js8-rx.md`, `docs/reports/js8-host.md` ("What the protocol needs"), `ft8-rx.md` item 6, `ft8-fixes.md` items 1, 2 and 5. `docs/protocol.md` (the FT8 rows). In the fork: `pmr171_js8_glue.[ch]`, `pmr171_ft8_glue.c` (its link messages and `fx_cut` use). `pmr171/pmr171/oproto.py` and its vectors.

## What to do

1. **Link messages:** as `js8-rx.md` proposes (0x9A JS8_LIST, 0x9B JS8_MSG, 0x9C JS8_TABLE, 0x9D JS8_CTL for the submode and clock offset, cap bit 17), unless `protocol.md` shows those taken. FT8_STATE and FT8_CTL say plainly what they do with JS8 on (a mode value for each submode, or JS8 refused there and taken only by JS8_CTL: your choice, written in `protocol.md`). Rows in `protocol.md`, `oproto` C round-trip and bad-input tests, the Python codec with good and bad vectors.
2. **A slot cut by TX:** JS8 drops a slot TX interrupted, as FT8's `fx_cut` does, with a host case.
3. **Slices:** the longest candidate slice down to an M7 estimate of about 20 ms (fewer LDPC passes a slice or a split candidate), the whole and sliced decodes still equal in `test_sliced`. Say the host times and the load when measured.

## Leave alone

The screen files, `ui_spectrum.c`, `pmr171_uimodes_glue.c`, `pmr171_uiapps_glue.c`, the panel DMA, the store, `firmware/txpolicy/`. No key-up, no TX path, no change to how FT8 sends. `firmware/third_party/js8call` stays unchanged. Never the serial EEPROM or flash sectors 0, 14 or 15. Commit nothing from `vendor/` or `swd/`.

## Checks

On the final commits: pytest for the codec; detached, `setsid -w nohup sh -c 'make -s -C firmware check test > $CLAUDE_JOB_DIR/tmp/js8link-checks.log 2>&1' >/dev/null 2>&1 & echo $!`, waited in one call with `timeout 590 tail --pid=<pid> -f /dev/null; tail -3 $CLAUDE_JOB_DIR/tmp/js8link-checks.log` (the machine is loaded: allow two waits).

## Report

`docs/reports/js8-link.md`, at most 25 lines: each item with commits, the slice times, Next. Branch `js8-link` pushed in both repositories. Hand back at most 5 lines.
