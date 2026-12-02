# chan-list-2: A/B back to the VFO, the knob press in the list, the list keeps its keys

Agent: pmr171-dev, Opus high (code that runs on the radio, next to the TX keys). Call budget 22, hard: about 4 for reading, 12 for the code and host tests, the last 6 for the report. Items in priority order. Written 2 Dec 2026 05:11 UTC by the coordinator. Both repositories, no ARM builds, no panelsim, no full suite, no device calls: a merge check is running on this machine, so run only the host tests you need by name (`make -s -C firmware test_chanui test_uikeys` or as the makefile names them). The coordinator runs the rest in the next merge check. Past about 150k tokens of context with work left: commit, push, write what's left in the report, stop.

## Start

Worktree `/home/user/Work/pmr171-wt/chan-list-2`, branch `chan-list-2` in both repositories (from `chan-list`: main b963051, fork 33858120). Read `docs/reports/chan-list.md` (item 1 and Next 2-3) and the table rows of `docs/keys-plan.md` for A/B and the knob first.

## Why

chan-list built `CUI_K_AB` in chanui, but no real key reaches it: once in channel mode the radio can't get back to the VFO (closing the list goes back to the channel in use). The plan's table, agreed with the channels list: "A/B: swap A and B (channel mode: back to the VFO)". These are presses inside the new list and channel mode, not changes to any hold.

## What to do

1. **A/B press** in channel mode and while the list is up: to the VFO (`CUI_K_AB`), through `uk_chan_codes` (`firmware/uikeys`) and the glue. In VFO mode A/B press stays the swap; A/B hold (copy A to B) unchanged everywhere. Host tests in test_uikeys and test_chanui.
2. **The knob press in the list** does what MENU does there (pick a used line, save on an empty one). If the knob press and MENU reach the radio as one code, say so and there's nothing to route; if the knob press arrives as its own code, route it only while the list is up. Outside the list nothing changes: AF hold stays mute.
3. **The list keeps its keys** (chan-list Next 3): while the list is up, keys outside its codes (MODE, BW, AF, PA, RF and the rest, press and hold) do nothing, so nothing changes the radio under the list. PTT and the TX path are not touched. If the radio goes to TX while the list is up, the list closes as LEFT closes it, so the TX screen draws: read the TX state only, never change it. Host test if the glue's part can be tested; else say how the device run checks it.

## Leave alone

Every other key's press and hold (the owner, 2 Dec 2026: no more changes to holds), `firmware/txpolicy/`, the TX path and PTT, the store and `uhsdr_flash.c`, `MPU_Config`, the linker script, start-up code, `firmware/mainview/`, the scope, the mockup. Never the serial EEPROM or flash sectors 0, 14 or 15. Commit nothing from `vendor/` or `swd/`, no PNGs. Any header with `<stdbool.h>` goes after UHSDR's headers. If a new glue call is linked by panelsim, add its stub to `tools/panelsim/main/stubs.c`.

## Report

`docs/reports/chan-list-2.md`, at most 25 lines: each item with commits and tests (by name, with counts), which code the knob press is, what the device run should check, Next. Branch pushed in both repositories. Hand back at most 5 lines.
