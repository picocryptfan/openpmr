# fonts-bank2: our font tables to flash sectors 8-9, so bank 1 keeps its 64 KB

Agent: pmr171-dev, Opus high (flash placement of data the radio draws from). Call budget 20, hard: about 4 for reading, 10 for the change, one build and the checks, the last 4 for the report. Written 2 Dec 2026 06:32 UTC by the coordinator. Both repositories. One ARM build is yours: `tools/build-uhsdr.sh firmware-pmr171-rx` then `tools/build-uhsdr.sh firmware-pmr171`, one at a time, only through that script (it waits for a quiet machine), each in a call with `timeout` set above its length. No device calls. Past about 150k tokens of context with work left: commit, push, write what's left in the report, stop.

## Start

Worktree `/home/user/Work/pmr171-wt/fonts-bank2`, branch `fonts-bank2` in both repositories (main be09670, fork 5639d76b). Read the comment above `.bank2_ro` in `uhsdr/mchf-eclipse/linker/arm-gcc-link_h7_pmr171.ld` and check 5 in `tools/check-pmr171-layout.sh` first.

## Why

Merge check 4 (06:16 UTC) failed the PMR-171 build's layout check: "52612 B free in bank 1 (image ends at 0x080f327c), under 65536". layouts-3 added two 16 px fonts. All our font tables (`p171_font_*_data` and `p171_font_*_glyph` in `drivers/pmr171/pmr171_font_tables.c`, about 55 KB) sit in bank 1. Sectors 8-9 have about 130 KB free and are meant for large read-only tables (`.bank2_ro`, as `firmware/js8/js8_tables.h` marks JS8's with `JS8_BANK2`).

## What to do

1. Put each font's data and glyph arrays in `.bank2_ro.font` through `tools/fonts/make_font_tables.py` (a macro in `pmr171_font_tables.h` that is empty for host builds, as JS8_BANK2 is), and regenerate `pmr171_font_tables.c` with it; the regenerated file differs only by that mark. UHSDR's own fonts stay where they are.
2. Build both targets. The layout check must pass, check 5 included: no code in bank 2 and no bank-2 read reachable from an interrupt handler. If check 5 finds a font drawn from an interrupt, stop and say where; don't move that font or weaken the check. Give the bank 1 free bytes before and after.
3. panelsim and the host tests that include the font (`make -s -C firmware test_mainview`) still pass; panelsim only after both builds end.

## Leave alone

The linker script, `tools/check-pmr171-layout.sh` and its 64 KB rule, the store and `uhsdr_flash.c`, `MPU_Config`, start-up code, `firmware/txpolicy/`, the TX path, the glyphs themselves. Never the serial EEPROM or flash sectors 0, 14 or 15. Commit nothing from `vendor/` or `swd/`, no PNGs, no ELFs.

## Report

`docs/reports/fonts-bank2.md`, at most 15 lines: the change, the free bytes before and after, the checks with their lines, Next. Branch pushed in both repositories. Hand back at most 4 lines.
