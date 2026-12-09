# apps-fix-2: apps-review's findings 1-3 fixed (report)

Branch `apps-fix` in both repositories. Base main 205cd9bf, fork 354fc286.

## Finding 1: the web app takes every table group (main 9cd20d45)
- `web/settings.js:10-15`: no `UHSDR = 0xD00C` bound; a table group is any group 0xD001-0xDFFF except the one labelled "UHSDR menu" (`uhsdr()`, `inTable()`, `tableGroup()`, `:58-68`), so A-CALL 0xD00C and Broadcast FM 0xD00D are pages, their rows get SET_DESC, and restore matches FM station/volume by id.
- `web/demo.js:41-60`: the radio's ids (System 0xD00B, A-CALL 0xD00C, Broadcast FM 0xD00D with rows 513, 514); the demo's UHSDR tree moved to 0xD00E.
- Tests: `web/test/pages.test.js:31-33,107-108` take the radio's ids; new test in `web/test/settings.test.js` (groups 0xD00C, 0xD00D, 0xD01F, UHSDR menu at 0xD020). With the old `settings.js`: 4 fail (the new test, the pages test, the UHSDR menu test, "the menu read, a step and a set"); with the fix 267 of 267 pass.

## Finding 2: Request_TxOn's expander writes only from the main loop (fork 00f19219)
- `radio_management.c:1811`, `:1822`: `Pmr171Music_End` (receive-only image) and `RadioManagement_FmRefuse` run only when `__get_IPSR() == 0`, the guard `SwitchTxRx` uses (`:1181`); from an interrupt the request is only noted and `SwitchTxRx` closes MUSIC and FM on the main loop before any TX switch write.
- No host test: no host test builds `radio_management.c` (UHSDR's file; it needs `ts`, the codec and oscillator layers), and extracting the function would test a copy.

## Finding 3: A-CALL's entry stops at 32 (main ec108f33, fork 009e3efe)
- `firmware/t9/t9.h:51`, `t9.c:47-52`, `:253-257`: `t9_set_max()`, a target's own limit under the alphabet's. `pmr171_acall_glue.c` `edit_open` sets 32; a refused key at the limit says "32 characters at most"; the "n left" line is `t9_left()`, never below 0.
- Tests: `test_t9.c` (bounded and not; the old t9 has no `t9_set_max`, so it does not build there); `test_acall_glue.c:126-134` changed: the 33rd key is refused and saving keeps the 32 (it had asserted the old refusal at save). With the old glue: 3 failed; with the fix 84 checks, 0 failed.

## Item 4 (MUSIC, GPS, APRS, HFSS redraws): not done, out of calls
