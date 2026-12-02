# modes-set: each mode's settings from the Modes list, the way the CW keyer opens

Agent: pmr171-dev, Opus high (code that runs on the radio). Call budget 40, hard: about 6 for reading, 22 for the code and host tests, 4 for the mockup, the last 6 for the report. Items in priority order. Written 2 Dec 2026 06:17 UTC by the coordinator. Both repositories, no ARM builds, no panelsim, no full suite, no device calls: merge check 4 runs on this machine until about 06:50 UTC, so run only the host tests you need by name (`make -s -C firmware test_uikeys test_uiapps`, or as the makefile names them). `scan-fix` works beside you on the scan engine and chanui: leave those alone. Past about 150k tokens of context with work left: commit, push, write what's left in the report, stop.

## Start

Worktree `/home/user/Work/pmr171-wt/modes-set`, branch `modes-set` in both repositories (main be09670, fork 5639d76b). Read `docs/reports/keys-1b.md` (item 1, the CW path), `firmware/uikeys/uikeys.c` around `modes_key`, and the Modes list in `docs/screen-mockup.html` first.

## The owner (2 Dec 2026 about 06:15 UTC, on image U)

"cw keyer is found by pressing right arrow. It works very well and all mode specific. Settings should be reached the same way." So: in the Modes list (MODE double press), ▶ on any mode opens that mode's own settings, as ▶ on CW opens the keyer.

## What to do

1. **A settings panel per mode**, opened by ▶ on its Modes list row; ◀ goes back to the list, as on CW. Fill each from settings the radio already has (UHSDR menu items, our SET rows and config ids); invent no new radio function. List what each panel holds in the report. A starting point, trimmed to what exists: LSB and USB (RX and TX filter width, AGC, compressor, mic gain), AM (filter width, AGC), FM (squelch, deviation, CTCSS and DCS, repeater offset), RTTY (baud, shift, polarity), PSK31, FT8 and JS8 (their audio level, TX power, the home screen's own settings). A mode with nothing of its own says so in one line on its panel rather than having none.
2. **The same settings stay where they are** in SET and the web app's Settings list, as the keyer's are; if a mode's settings have no web app group yet, add it as the keyer's was added.
3. **Host tests**: ▶ on each Modes row opens its panel, ◀ returns, test_uikeys no longer marks any of the new panels unreachable. No key's press or hold changes outside the Modes list.
4. **The mockup**: ▶ on a Modes row opens that mode's panel, matching the radio's.

## Leave alone

Every key's press and hold outside the Modes list (the owner: no more hold changes), the scan engine and chanui, `firmware/txpolicy/`, the TX path and PTT, the store and `uhsdr_flash.c`, `MPU_Config`, the linker script, start-up code, the main view's layout and fonts. Never the serial EEPROM or flash sectors 0, 14 or 15. Commit nothing from `vendor/` or `swd/`, no PNGs. Any header with `<stdbool.h>` goes after UHSDR's headers. If a new glue call is linked by panelsim, add its stub to `tools/panelsim/main/stubs.c`.

## Report

`docs/reports/modes-set.md`, at most 30 lines: each mode's panel and what it holds, each item with commits and tests (by name, with counts), what the device run should check, Next. Branch pushed in both repositories. Hand back at most 5 lines.
