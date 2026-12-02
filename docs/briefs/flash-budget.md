# flash-budget: what fills the flash, what's left, and where room can come from

Agent: pmr171-dev, Opus high (decisions on what the radio's image can hold). Call budget 26, hard: about 4 for reading, 14 for measuring, 2 for the merge check line, the last 6 for the report. Written 2 Dec 2026 06:38 UTC by the coordinator. Main repository only, read the fork. No ARM builds (merge check 4 and `fonts-bank2` build on this machine), no device calls: measure from the ELFs already built in `/home/user/Work/pmr171-open-source/build/uhsdr/` (copy them into your worktree's `build/` first, as they get rebuilt). Past about 150k tokens of context with work left: commit, push, write what's left in the report, stop.

## Start

Worktree `/home/user/Work/pmr171-wt/flash-budget`, branch `flash-budget` (main be09670). Read the memory map at the top of `uhsdr/mchf-eclipse/linker/arm-gcc-link_h7_pmr171.ld`, check 5 in `tools/check-pmr171-layout.sh`, and the budget lines of `docs/reports/coverage-design.md` (29 Nov: 566.8 KiB used of 1152) first.

## The owner (2 Dec 2026 about 06:37 UTC)

"Do we have to worry about how much space this radio has? I've asked for two large asks, t9 and a larger font. And I'm inclined to increase the spectrum speed. Are we going to run out of space?"

Today (coordinator, from `tools/check-pmr171-layout.sh`): the full PMR-171 image uses 864 892 B of bank 1 (52 612 free, under the 64 KiB rule) and 131 604 B of sectors 8-9; the rx image 836 272 and 110 004. `fonts-bank2` is moving our font tables (about 55 KB) to sectors 8-9. T9 is not in the image yet: its word list is about 49 KB and its code a few KB (`firmware/t9/`).

## What to do

1. **Where the bytes go**: flash use of both images by part (UHSDR core and UI, UHSDR DSP, codec2 and FreeDV, JS8, FT8, our `firmware/` modules one by one, our fonts, UHSDR fonts, HAL and drivers, newlib and libm), from the ELFs' symbols with their source files (`arm-none-eabi-nm -l -S` or `readelf --debug-dump=decodedline`; a link map if the build can make one, said as Next only). A table, KiB, with how sure each line is.
2. **What's left**, now and after `fonts-bank2` and T9: bank 1 (with and without the 64 KiB rule), sectors 8-9, total; and the growth since 29 Nov.
3. **Where room can come from**, each with its size and cost, measured or labelled a guess: UHSDR code the PMR-171 never runs (other boards, the mcHF touchscreen, menus we replaced); `-Os` on UI-only files; compressed fonts and word lists; JS8's share; and the config store: how many of sectors 10-13 our store really uses (read `uhsdr_flash.c` and our store code, change nothing). Rank them.
4. **The spectrum speed**: what a faster scope costs (flash, RAM, CPU time per frame in the main loop and the audio interrupt), from the code; what to measure on the radio.
5. **A size line in the merge check** (`tools/merge-check.sh`): bank 1 free, sectors 8-9 free, total free, for the PMR-171 and rx images, from `tools/check-pmr171-layout.sh`'s output. One line, no new failure rule.

## Leave alone

The fork's code, the linker script, the layout check's rules, the store and `uhsdr_flash.c`, `MPU_Config`, start-up code, `firmware/txpolicy/`, the TX path. Never the serial EEPROM or flash sectors 0, 14 or 15. Commit nothing from `vendor/` or `swd/`, no ELFs, no maps, no PNGs.

## Report

`docs/reports/flash-budget.md`, at most 45 lines: the tables, the ranked list, the spectrum speed's cost, a plain answer to the owner's question in two lines, Next. Branch pushed. Hand back at most 5 lines.
