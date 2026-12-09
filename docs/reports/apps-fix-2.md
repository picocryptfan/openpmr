# apps-fix-2: apps-review's findings 1-3 fixed (report)

Branch `apps-fix` in both repositories. Base main 205cd9bf, fork 354fc286.

## Finding 1: the web app takes every table group (main 9cd20d45)
- `web/settings.js:10-15`: no `UHSDR = 0xD00C` bound; a table group is any group 0xD001-0xDFFF except the one labelled "UHSDR menu" (`uhsdr()`, `inTable()`, `tableGroup()`, `:62-70`), so A-CALL 0xD00C and Broadcast FM 0xD00D are pages, their rows get SET_DESC, and restore matches FM station/volume by id.
- `web/demo.js:41-60`: the radio's ids (System 0xD00B, A-CALL 0xD00C, Broadcast FM 0xD00D with rows 513, 514); the demo's UHSDR tree moved to 0xD00E.
- Tests: `web/test/pages.test.js:31-33,107-108` take the radio's ids; new test in `web/test/settings.test.js` (groups 0xD00C, 0xD00D, 0xD01F, UHSDR menu at 0xD020). With the old `settings.js`: 4 fail (the new test, the pages test, the UHSDR menu test, "the menu read, a step and a set"); with the fix 267 of 267 pass.

## Finding 2: Request_TxOn's expander writes only from the main loop (fork 00f19219)
- `radio_management.c:1811`, `:1822`: `Pmr171Music_End` (receive-only image) and `RadioManagement_FmRefuse` run only when `__get_IPSR() == 0`, the guard `SwitchTxRx` uses (`:1181`); from an interrupt the request is only noted and `SwitchTxRx` closes MUSIC and FM on the main loop before any TX switch write.
- No host test: no host test builds `radio_management.c` (UHSDR's file; it needs `ts`, the codec and oscillator layers), and extracting the function would test a copy.

## Finding 3: A-CALL's entry stops at 32 (main ec108f33, fork 009e3efe)
- `firmware/t9/t9.h:50`, `:76`, `t9.c:47-52`, `:253-257`: `t9_set_max()`, a target's own limit under the alphabet's. `pmr171_acall_glue.c:191` (`edit_open`) sets 32; a refused key at the limit says "32 characters at most"; the "n left" line is `t9_left()`, never below 0.
- Tests: `test_t9.c` (bounded and not; the old t9 has no `t9_set_max`, so it does not build there); `test_acall_glue.c:126-134` changed: the 33rd key is refused and saving keeps the 32 (it had asserted the old refusal at save). With the old glue: 3 failed; with the fix 84 checks, 0 failed.

## Checks (main 3a029878, fork 009e3efe; the code of ec108f33 and 009e3efe, 00:34-01:00 UTC)
- `build-uhsdr.sh firmware-pmr171`: rc 0, 36 warnings, layout ok, pins ok (57), eeprom ok; bank 1 73,412 B free (floor 65,536 B met). ELF `/home/user/Work/pmr171-open-source/build/flash/apps-fix-2-009e3efe.elf`, 9,499,356 B, checked to exist. `-rx`: rc 0, 36 warnings, layout ok, pins ok (53), bank 1 139,112 B free.
- panelsim: rc 0, 116/116 scenes pass, 0 new warnings. `node --test web/test/`: 267 pass, 0 fail.
- `make -s -C firmware check test FLASH_SRC=/nonexistent`: rc 0; settings-rows-check 0 failing; t9 all passed; test_acall_glue 84 checks, 0 failed.
- Item 4 untouched: TX lock and TX range defaults and every TX check as they were.

## Next: item 4 (MUSIC, GPS, APRS, HFSS redraws over the key line), not done, out of calls
- Sites: `pmr171_uiapps_glue.c` `banded(16, 212, ...)` at `:2589`, `:2609`, `:2681`, `:2688`, `:2697`, `:2707`, and the bodies' `rect(0, 16, W, 212, bg)` (`gps_body`, `hop_body`, `aprs_body`, `mu_body`); A-CALL's fix is `rect(0, 16, W, 208)` and `banded(16, 208, ...)`. APRS's list comment says rows 40-224 (`#define AP_Y0`): check its last row stays above 224.
- The scenes `gps`, `hfss`, `aprs`, `music` pass with the old redraw, so a new scene must step past the timed redraw (MUSIC, HFSS 500 ms; GPS 1 s; APRS a new station or 10 s) as `acallrun` does; panelsim has no scene filter, so showing the fail-before takes a full run on fork 009e3efe with the new scenes.
