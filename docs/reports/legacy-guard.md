# legacy-guard: the guard against old UHSDR code, and the first deletions

Brief `docs/briefs/legacy-guard.md`. Branch `legacy-guard` in both repositories, base main feec6d8e, fork 04e75e15; checks ran on fork 27f31214.

- Guard (main 4121e62f): `tools/check-legacy-symbols.sh` reads `tools/legacy-symbols.txt` (40 names, one line each with its map row) and fails when `nm` finds one in the ELF, a GCC/LTO suffix (`.part.0`, `.lto_priv.0`) ignored. `build-uhsdr.sh` runs it after the layout check for firmware-pmr171 and -rx. Negative tests: on the image built from fork 04e75e15 before the deletions (stamp matches that commit) it fails, 26 of 40 linked; `legacyneg` runs every build on `tools/legacy-negtest/listed.c` (a listed global and a listed static, both named) and with a failing nm. After the deletions: "none of the 40 listed old UHSDR symbols is linked". Plan § 2 asked for a negtest image built with `-DPMR171_LEGACY_NEGTEST`; a test object does the same job without a second firmware build.
- M1, old meters (fork fcc94949): the stubs and the old meter code compiled out; the start-up scale, S-meter, dBm and the F2-hold redraw call the main view (`Pmr171MainView_*`) directly, as the stubs did.
- K4, touch (a262866e): touch handling, calibration run, touch region checks, spectrum touch actions and the six layout touch tables out; the TOUCHSCREEN_ACTIVE key row out. `ui_vkeybrd.c` was already out.
- H1, Si570 (fbae3e36): `USE_OSC_SI570` off; `osc_si570.c` has no guard of its own, so it compiles and nothing of it links.
- H2, HMC1023 (532f869a, 00886753, 27f31214): `USE_HMC1023` off, its state and its six debug menu rows under the same define.
- D5, displays (e4f7ed1b): ILI932x and RA8875 off. Not done: ILI9486 (its `_ILI` draw functions serve the ST7789V and are linked) and `USE_DISP_480_320` (changes spectrum and menu code): plan row D5 says 0 symbols, which is wrong for those two.
- Sizes: text 1065677 to 1060093 B; bank 1 free 71008 to 79020 B (+8012). Sectors 8-9 used rose 223133 to 225565 B, not traced.
- Checks on fork 27f31214: build rc=0, warnings 41, errors 0; flash guard 59 checks 0 failed; layout, eeprom, pins, saicheck, bool order and the legacy check ok. Warnings: 41 against baseline 37; the five extra are `-Wenum-compare` in `pmr171_menu_glue.c:122` from the dsp-fix merge in the base, and one in `uhsdr_hmc1023.c` went (by file against the main checkout's last log; no base build).
- ELF: `build/flash/legacy-guard-27f31214.elf` (9281996 B).
- Panelsim: panelsim rc=0 panelsim: host build 0 warnings, main build 0 new fork warnings and 0 in panelsim's own files, start-up 20 commands from. Make check test: still running at hand-back, see Next.
- On the radio: the main view, Settings and Apps with a strong signal on receive, no old scale anywhere; the TX meter only at the next planned key-up.

Next: panelsim and make check test run detached (pid 1815190, summary `$CLAUDE_JOB_DIR/tmp/lg-b/sum.txt`); read the last two lines of the summary. Then raise `tools/warnings-baseline` firmware-pmr171 to 42 if the coordinator agrees, and trace the sectors 8-9 growth.
