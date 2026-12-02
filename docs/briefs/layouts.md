# layouts: the display key steps five screen layouts

Agent: pmr171-dev, Opus high (code that runs on the radio). Call budget 36, hard: about 6 for reading, 20 for the code, tests and pictures, 4 for the checks, the last 6 for the report. Items in priority order. Written 2 Dec 2026 04:55 UTC by the coordinator. Both repositories, no ARM builds (the coordinator builds), no device calls. `chan-list` works beside you on the channels list, BAND hold and the scan: leave those alone. Past about 150k tokens of context with work left: commit, push, write what's left in the report, stop.

## Start

Worktree `/home/user/Work/pmr171-wt/layouts`, branch `layouts` in both repositories (main bb8f7aa, fork be0fc010: ui-finish-3 and keys-1b merged, their merge check running). Read `docs/reports/ui-finish-3.md` and `docs/keys-plan.md` (cost, job 2) first.

## The owner's rules (2 Dec 2026)

"The display key steps 1/3, 2/5, 1/2, waterfall only, spectrum only" (the spectrum's share of the area under the top). NR hold stays the display key (today `P171_UA_DISPLAY`, UHSDR's waterfall/scope toggle). The screen is built exactly as the mockup (`docs/screen-mockup.html`); no break between spectrum and waterfall, no divider under the top area.

## What to do

1. **Five layouts on NR hold**, in that order, wrapping: the main view's geometry (`MV_SPEC_SHARE` and the rows under `MV_TOP`) from a table keyed by the layout, the scope and waterfall resized and cleared on each step, the edge labels placed as ui-finish-3 placed them. UHSDR's scope and waterfall buffers are fixed sizes: say what limits each layout and keep every buffer access in bounds. Host tests for the geometry table (rows add up to 240 with the key line, nothing overlaps).
2. **Kept across power-off**: config id 561 (`EEPROM_FIRST_UNUSED` 562; uiapps' `_Static_assert`s on `UA_ID_END` and `UK_ID_MODE_KEYS` stay true), default 1/3; a SET row and the web app's row (both the five names).
3. **The mockup**: its display key steps the same five, from one table like the radio's.
4. **Pictures**: a panelsim scene per layout against the mockup.

## Leave alone

The channels list, BAND hold, the scan, `firmware/chanui`, `firmware/scan`; `firmware/txpolicy/`, the TX path and PTT, the store's write path and `uhsdr_flash.c`, `MPU_Config`, the linker script, start-up code. Never the serial EEPROM or flash sectors 0, 14 or 15. Commit nothing from `vendor/` or `swd/`, no PNGs. Any header with `<stdbool.h>` goes after UHSDR's headers; a new call from glue panelsim builds needs a stub in `tools/panelsim/main/stubs.c`.

## Checks

The host tests your change touches, by name (`test_mainview` or the one that covers it, `test_uikeys`, `test_uiapps`, and any you add), not the full suite (GUIDE: the merge check runs it). panelsim `check.py` only after `/home/user/Work/pmr171-open-source/build/merge-check.txt` ends with a `DONE` line (no simulator or build beside the merge check), then once more on your final commits. Write each checks line from the finished run's own totals.

## Report

`docs/reports/layouts.md`, at most 30 lines: each item with commits and tests, each layout's rows, the buffer limits, what still differs from the mockup, Next. Branch pushed in both repositories. Hand back at most 5 lines.
