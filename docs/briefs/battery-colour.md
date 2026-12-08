# battery-colour: the stock's low-battery levels, and the voltage shown in colour

Agent: pmr171-dev, Opus high (power and the stock image). Call budget 50, hard: 18 for the stock trace, 22 for the colour and its tests, 10 for the builds and the report. No device, no `openocd`, no USB serial port, no key-up. Never guess (a hard rule since 8 Dec 2026): what the image or the code can't show is written not known, with what would settle it. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Why

The owner (8 Dec 2026): "Battery voltage needs a color indicator showing how low the battery is, check if stock had a certain voltage it shut off at."

## Start

Worktree `/home/user/Work/pmr171-wt/battery-colour`, branch `battery-colour` in both repositories (main and fork as `tools/wt-new.sh` made them). Read by search and ranges: `docs/stock-firmware.md` (the TX protection row at about line 108: NO TX under 5.50 V; the battery, charger and DC-in lines), `docs/briefs/hw-static-3.md` and `docs/hardware-unknowns.md`'s "hw-static" section for how the stock image is traced (the SWD dump `~/Work/pmr171-re/swd/dump-*/flash_2M.bin`, read only, never committed), our voltage path (`pmr171_meters_glue.c`, `firmware/meters/`, `meters_low_battery`, the low-voltage rows `ST_R_LOWV_ON` and `ST_R_LOWV_AT`, the firmware update's battery rule), and where the main view draws the voltage.

## What to do

1. **The stock's levels** (static trace of the stock image): every voltage the stock compares the battery reading with: a warning, a power-off, a TX refusal, a charge state, and what each does (screen text, beep, power-off, TX refusal), and whether DC-in and the battery are told apart. Record them in `docs/stock-firmware.md` in our own words with the image addresses, and say plainly if the stock has no shut-off voltage.
2. **The colour**: the voltage on the main screen drawn green, yellow or red (and the battery icon if there is one) by the main view, never UHSDR's draw code. Levels from the stock's where it has them; where it doesn't, from the pack the manual names (charger 16.8 V, so 4S lithium-ion) with your source and reasons in the report, as settings rows if the stock had them as settings, fixed otherwise. Say how a DC supply (9-18 V in) shows, since it isn't a battery. A panelsim scene per colour with a box manifest; a host test of the level edges, each failing before.
3. If the stock shuts the radio off at a level, say what ours does at the same level today and recommend (don't build) what it should do; the owner decides.

TX Lock's default and the TX range's default stay; every protection holds (the 5.50 V TX refusal included). Leave `STATUS.md`, `README.md`, `CHANGELOG.md` alone. Scratch under `$CLAUDE_JOB_DIR/tmp/bc-*`, the stock trace's scratch deleted at the end. Every run through `tools/capped.sh`. Checks: `tools/build-uhsdr.sh firmware-pmr171` and `tools/build-uhsdr.sh firmware-pmr171-rx` (rc 0, warnings at most 36 each, layout, legacy and pin checks ok, bank 1 and sectors 8-9 free stated; ELF to `/home/user/Work/pmr171-open-source/build/flash/battery-colour-<fork hash>.elf`, checked to exist), your tests, the panelsim scenes. The coordinator runs the whole panelsim and `make check test`. Commit and push after each step, in both repositories where both change. Report `docs/reports/battery-colour.md`, at most 20 lines: the stock's levels with addresses, the colour levels and their sources, tests, checks, the owner's decision if any. Hand back at most 4 lines. Written 8 Dec 2026 by the coordinator.
