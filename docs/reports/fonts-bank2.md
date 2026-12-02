# fonts-bank2 report

Written 2 Dec 2026 by the fonts-bank2 job (pmr171-dev, Opus high).

1. Change: `tools/fonts/make_font_tables.py` (main c18749a) writes `P171_FONT_BANK2` into `pmr171_font_tables.h` (`__attribute__((section(".bank2_ro.font")))` when `PMR171_BOARD` and `__arm__`, empty elsewhere, as `JS8_BANK2` is) and puts it on each font's `_data` and `_glyph` arrays. Regenerated tables (fork 20dbadb4): the .c differs only by the mark on those 16 lines, the .h only by the 9-line macro block. The `_extra` arrays and `p171_font_t` structs stay in bank 1 (small). UHSDR's own fonts untouched.
2. Bank 1 free, firmware-pmr171: 52612 B before (merge check 4), 106308 B after (811196 B used); sectors 8-9 now 185300 B. firmware-pmr171-rx after: 134928 B free, sectors 8-9 163700 B.
3. Checks on fork 20dbadb4 with main c18749a: firmware-pmr171-rx rc=0 and firmware-pmr171 rc=0 (warnings 37, errors 0, flash guard 59 checks 0 failed); both "layout ok: 4 sections in 0x08020000-0x0813ffff", check 5 passed (no code in bank 2, no bank-2 read from a handler, 64 KB rule met); eeprom, pins, saicheck and bool order checks pass. `build/test_mainview`: 0 failed. panelsim check.py after both builds: rc=0 (panelsim: host build 0 warnings, main build 0 new fork warnings and 0 in panelsim's own files, start-up 20 commands from).
4. Brief vs code: `make -C firmware test_mainview` has no rule; the target is `build/test_mainview` (run as `firmware/build/test_mainview`).
5. Regeneration needs `build/fonts/venv` with freetype-py 2.5.1 and downloads the pinned Plex zip (SHA-256 checked); both deleted after.

Next: merge `fonts-bank2` in both repositories and rerun merge check 4.
