# app-about: the ABOUT app

Main 9597b676 (code), fork 059a8d8b (a8b848b5 code, 059a8d8b the Makefile fix). Written 07 Dec 2026 15:57 UTC.

- Shows: the ABOUT tile (9) opens "About": OpenPMR title, then 10 rows: Version (Pmr171_FirmwareName), OpenPMR commit (new PMR171_MAIN_COMMIT from the Makefile), UHSDR fork commit, Built (__DATE__ __TIME__), Board (rfp_board_name, else "unknown: receive only"), Serial number (the MCU's 96-bit id, 24 hex digits), Calibration from and Calibration (state), Source code (github.com/picocryptfan/openpmr), Licence (GPL-3.0-or-later; based on UHSDR). 8 rows fit: the knob or up/down scroll (no wrap), with a mark at the right edge; hold MENU or the knob goes back.
- Code: firmware/uiapps (UA_K_ABOUT, UA_V_ABOUT, ua_about_rows, ua_about_cal, about_key, bar); fork drivers/pmr171/pmr171_about_glue.c (Pmr171About_Cal: the one function the tx-enable job fills in; Pmr171About_Uid), draw_about in pmr171_uiapps_glue.c. Reuses strip, text, fit, mid, rfp_board, the eepromcal result. No UHSDR drawing or menu code.
- Tests: test_uiapps 22705 checks, 0 failed (on 9597b676, new test_about included). Panelsim scenes about, aboutend: not read; check.py last line: not read. make -C firmware check test: 0 suites so far, 0 failed.
- Firmware build: the first (a8b848b5) failed: a trailing make comment put spaces into -DPMR171_MAIN_COMMIT, so every file's bool-order check failed; fixed in 059a8d8b. Its rebuild (pid 1801451, log /home/user/.claude/jobs/8d7d82b5/tmp/app-about-run2/build.log) starts after the tests (pid 1793573, /home/user/.claude/jobs/8d7d82b5/tmp/app-about-run1/test.log); not seen by this job. Bank 1 free and the ELF copy to build/flash/app-about-059a8d8b.elf: not done.

## Next
1. When both pids end: check app-about-run2/summary says "build exit 0", no new warnings, bank 1 free above its floor; then cp build/uhsdr/firmware-pmr171*.elf to build/flash/app-about-059a8d8b.elf. Rerun check.py if it ran before the fix (it builds its own copy, so the Makefile fix does not touch it).
2. Owner checks on the radio: the tile opens About; serial number is 24 hex digits; board and calibration lines read right; knob scrolls to Licence and stops; hold MENU goes back and nothing of About stays drawn.
