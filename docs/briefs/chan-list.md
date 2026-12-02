# chan-list: the channels list on BAND hold, the filter byte, the scan's channel ranges

Agent: pmr171-dev, Opus high (code that runs on the radio). Call budget 40, hard: about 6 for reading, 24 for the code and host tests, 4 for the checks, the last 6 for the report. Items in priority order. Written 2 Dec 2026 04:55 UTC by the coordinator. Both repositories, no ARM builds (the coordinator builds), no device calls. `layouts` works beside you on the main view, the scope, the display key and the mockup: leave those alone. Past about 150k tokens of context with work left: commit, push, write what's left in the report, stop.

## Start

Worktree `/home/user/Work/pmr171-wt/chan-list`, branch `chan-list` in both repositories (main bb8f7aa, fork be0fc010: keys-1b and ui-finish-3 merged, their merge check running). Read `docs/keys-plan.md` "Channels on the radio (BAND hold)", `docs/reports/keys-1b.md` Next 2, and `docs/reports/channels-ui.md` by section.

## The owner's rules (2 Dec 2026)

BAND hold is the channels list (agreed 04:05 UTC; today it enters channel mode). "Besides what I said or explicitly agreed to let's not change any more of the long button presses now": no other key's press or hold changes. Inside the list, the keys work as the plan says.

## What to do

1. **The list on BAND hold**, as the plan: one line a channel (number, name, frequency, mode, markers for tone, split, skip), opens on the channel in use or the first empty one; save on an empty line (frequency, mode, filter, split, tones, power, then the name entry, MENU skips it); pick a used line (channel mode, as channels-ui built it); ▶ opens that channel's menu (save over, rename, tones, DCS, repeater offset, power, skip, delete; save over and delete ask once more); BAND hold again or ◀ closes; A/B goes back to the VFO. Draw it in the main view's fonts (`P171_FONT_13/14`), black ground as the mockup. Host tests for each action.
2. **The filter byte**: saved with a channel and used on recall (today a recall takes the mode's filter). Say which byte of the stock record it is and how a stock-written channel reads.
3. **The scan's channel ranges** (keys-1b Next 2): between two channels (ids 555-556), the channels list in VFO mode, the priority channel (560); drop their " *". Host tests.

No new config ids (`layouts` takes 561).

## Leave alone

`firmware/mainview/`, the scope, the display key (NR hold), `docs/screen-mockup.html`; `firmware/txpolicy/`, the TX path and PTT, the store's write path and `uhsdr_flash.c`, `MPU_Config`, the linker script, start-up code. Never the serial EEPROM or flash sectors 0, 14 or 15. Commit nothing from `vendor/` or `swd/`, no PNGs. Any header with `<stdbool.h>` goes after UHSDR's headers; a new call from glue panelsim builds needs a stub in `tools/panelsim/main/stubs.c`.

## Checks

The host tests your change touches, by name (`test_chanui`, `test_scan`, `test_uikeys`, `chanstore` and any you add), not the full suite (GUIDE: the merge check runs it). panelsim `check.py` once at the end, and only after `/home/user/Work/pmr171-open-source/build/merge-check.txt` ends with a `DONE` line (no simulator or build beside the merge check). Write each checks line from the finished run's own totals.

## Report

`docs/reports/chan-list.md`, at most 30 lines: each item with commits and tests, the list's look in words (for the mockup job), the filter byte, Next. Branch pushed in both repositories. Hand back at most 5 lines.
