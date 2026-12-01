# js8-rx: JS8 receive on the radio, its screen and its link messages

Agent: pmr171-dev, Opus high (code that runs on the radio). Call budget 44, hard: about 8 for reading, 26 for code, tests and pictures, 5 for the checks, the last 5 for the report. Items in priority order. Written 1 Dec 2026 23:00 UTC by the coordinator. Both repositories, no ARM builds (the coordinator builds the image), no device calls. `ui-fix-3` runs beside you on the text and FT8 screens in `pmr171_uimodes_glue.c` and on `ui_spectrum.c`: put your screen in a file of your own and keep your change to `pmr171_uimodes_glue.c` to a small hook.

## Why

The owner asked when JS8 will be in (1 Dec 2026). `firmware/js8/` is host-built and tested (`docs/reports/js8-host.md`: its "glue" paragraph says what the radio needs). FT8 and FT4 receive went in the same way: `docs/reports/ft8-rx.md` and `ft8-fixes.md`. Sending is the next job (`js8-tx`), as with FT8.

## Read only

`js8-host.md`, `ft8-rx.md` (items 1-6), `ft8-fixes.md` (items 1-2). In the fork, by function: `drivers/pmr171/pmr171_ft8_glue.c` (the feed, the slices, the clock, the menu, the link messages), the FT8 screen in `pmr171_uimodes_glue.c`. `docs/protocol.md` (the FT8 rows, the next free types and cap bit). The mockup's FT8 view in `docs/screen-mockup.html` (by name, not the whole file). `tools/panelsim/` (`check.py`, `scene.c`).

## What to do

1. **Feed, clock, slices:** JS8's four submodes (Normal, Fast, Turbo, Slow) on the same audio tap, ring, arena (`pmr171_fx_arena`, one large mode at a time), clock (RTC or the link's FT8_CLOCK) and no-work-during-TX rule as FT8. Decode work in slices from the main loop: say each slice's longest time on the host and the M7 estimate, against FT8's aim of about 20 ms.
2. **Mode setting:** JS8 and its submode in the same setting as FT8 and FT4 (config id 523), off by default. The station's callsign is FT8's (ids 525-530).
3. **The word list** (owner's item 18, default taken: "If you say nothing, that's what's built"): the most common words in about 150 KB on the radio; the full list stays with the phone or laptop. First measure the headroom: `arm-none-eabi-size` of image O's ELF (`build/flash/rx-1ccb99e3-m96528b9-*.elf`, once the coordinator has built it, else `build/uhsdr/fw-i40h7-pmr171-rx.elf`) against the app region in `tools/check-pmr171-layout.sh`. If 150 KB plus the JS8 code doesn't fit with 64 KB to spare, size the list to fit and say what was cut.
4. **Screen:** first a JS8 view in `docs/screen-mockup.html` in the FT8 view's form (the same strip, list and key line; the activity list and the messages to our callsign), then the same on the radio in P171 Mono, and a panelsim `js8` scene. Look at its picture beside the mockup's yourself and list what differs.
5. **Link messages:** per `js8-host.md`'s "What the protocol needs": a decode message per slot, joined messages, the activity and inbox tables, and the controls receive needs (submode, clock offset); a cap bit. `docs/protocol.md` rows, `oproto` C round-trip tests, the Python codec (`pmr171/pmr171/oproto.py`) with good and bad vectors.

## Leave alone

The text and FT8 screens' functions, `ui_spectrum.c`, `pmr171_uiapps_glue.c`, `ui_lcd_hy28.c`, the panel DMA, the store, `firmware/txpolicy/`. No key-up, no TX path, no change to how FT8 sends. Never the serial EEPROM or flash sectors 0, 14 or 15. Commit nothing from `vendor/` or `swd/`, no PNGs. `firmware/third_party/js8call` stays unchanged.

## Checks

On the final commits: panelsim `check.py` all scenes pass; the changed fork files with `arm-none-eabi-gcc -fsyntax-only -Wall -Wextra` as `boot-screen` did; pytest for the codec; and detached: `setsid -w nohup sh -c 'make -s -C firmware check test > $CLAUDE_JOB_DIR/tmp/js8rx-checks.log 2>&1' >/dev/null 2>&1 & echo $!`, waited in one call with `timeout 590 tail --pid=<pid> -f /dev/null; tail -3 $CLAUDE_JOB_DIR/tmp/js8rx-checks.log` (the store test alone takes about 6 minutes).

## Report

`docs/reports/js8-rx.md`, at most 30 lines: each item with commits, the headroom and the word list's size, the slice times, what still differs on the screen, Next. Branch `js8-rx` pushed in both repositories. Hand back at most 5 lines.
