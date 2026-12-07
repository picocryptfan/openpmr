# ui-fixes: Apps grid, battery by the clock, power key, seconds (7 Dec 2026)

Branches `ui-fixes`: main (base 559915a6), fork faf72158 (base b1afa861). `docs/reports/button-test.md`, named in the brief, does not exist; `hold-trace.md` gave code 16.

- Power key: `uk_key_of_code` (`firmware/uikeys/uikeys.c:162`) had no case for code 16, so `[UK_PWR]` (line 34) was never reached. Fix (main 0c2269a7): code 16 maps to `UK_PWR`. New `test_power_key` and the `test_codes` row (it asserted 16 unmapped) failed before (4 checks), pass after: a short press is `UK_A_METER`; on main, with a panel up, in digit entry, asleep or as a double it is never `UK_A_POWER_OFF`. The hold's `UK_A_POWER_OFF` still has no case in `pmr171_uikeys_glue.c` (default: "Not in this image yet"); unchanged. Code 10 left alone.
- Apps tiles 3-4: the line through "GPS" and "FHS" lies in `mv_layout`'s `smeter` box (`mainview.c:27`, x 178-310, y 27-49), where UHSDR's old S-meter drew; smeter-fix ada596e5 (our base) already stops that draw. A guess with evidence: not seen in the sim; check on the radio.
- Apps tiles 10-12: `tile()` numbered only `i < 9`. Every tile now shows its number (fork d68e27c2); keys 1-9 still open 1-9, the knob reaches 10-12 (no key exists for them).
- Help line: `apps_bottom()` printed one 16 px line and `fit()` cut it silently. Tiles are now 58 px (`TILE_H`); the help gets two lines, split at the last space that fits.
- Selected tile's small label: ink on amber in the thin 13 px font; now bold 14 px (`F11B`) on the selected tile.
- Battery by the clock: `Pmr171MainView_Voltage` fed only the VFO line's right and dropped readings while hidden. Now (fork d68e27c2, c29d7754, faf72158) it keeps them, and `strip_right()` draws "13.8 V" beside the clock on the main strip, `clock_draw_if()` on every apps strip, dim or in the low-supply colour (`volts_col`). `meter` unchanged.
- Seconds: `Pmr171MainView_Clock(h, m, s)` (caller `ui_driver.c:8144`, the 1 s RTC timer, UTC) and `ClockText` give "hh:mm:ss"; each second only the clock's fixed-width box is drawn over in place (no clear, no flash).
- Shared files: `ui_driver.c:8144` (one line; `settings-finish` owns local time), `pmr171_mainview_glue.c`.
- Tests on main 972b70c2 + fork faf72158: `test_uikeys` 12315 checks 0 failed; `test_mainview` 0 failed; `test_uiapps` 21632 checks 0 failed. Full `make check test`: cut off by my 280 s timeout, 0 failures in its log so far: not a full pass.
- Build, fork faf72158: `firmware-pmr171` rc=0, errors 0, warnings 37 (smeter-fix's 37: none new); flash guard 59 checks 0 failed; layout ok; saicheck pass; bool order 167 files 0 failing. Bank 1: 71248 B free. Two earlier builds failed on my own errors (a `<stdbool.h>` include, an open comment), fixed in c29d7754 and faf72158.
- Panel sim (all scenes, main 972b70c2 + fork faf72158): 74 ok, 2 failing battery links 
- ELF: `build/flash/ui-fixes-faf72158.elf` in the worktree (gitignored).

## ui-fixes-2 (main 7eb7698c, fork 4a187b83)
- `battery`: the strip's volts box was narrower than "--.- V" (58 px), so the next value's gap fill cut into it. `strip_right()` sizes the box for "--.- V"; `box_text()` clears the whole box once when its text's width changes. Its "against main" also failed: the sim's `mode` region (the whole strip) now holds the volts, so it is split into `mode` (x 0-253) and `svolt` (254-319), and the battery scene must differ in `svolt` too (`sim_main.c`, `check.py` DIFFER). A test change, made because the strip's volts are this job's own feature.
- `links`: `strip()` (apps glue) cuts its items with `fit()` to end 7 px left of the volts box (and the clock's while the RTC runs); `right_w()` gives both widths, the volts box sized for "--.- V" as on main.
- Apps grid checks (`check_apps_grid()`, apps frame): tiles 3-4's side margins one colour; all 12 tiles numbered; 100+ px on each help line, none at the edge; the selected label's paired-pixel share 0.05 above every thin label's (0.76 against 0.68: a margin calibrated on today's frame, the weakest of the four). All passed on the old frame but the bold one at a 0.1 margin.
- Checks on main 7eb7698c + fork 4a187b83: panel sim 76/76 pass, apps grid ok; `make -C firmware check test` in full, rc 0, no failures; `firmware-pmr171` rc 0, warnings 37 (none new), errors 0; flash guard 59 checks 0 failed; layout ok; saicheck pass; bool order 0 failing. Bank 1: 70724 B free (524 B less).
- ELF: `build/flash/ui-fixes-faf72158.elf` (gitignored).

## Next
1. On the radio: the Apps grid, "13.8 V" (and "--.- V" with no reading) beside a running hh:mm:ss on main and apps strips, the Links strip's cut item, the power key's short press cycling the VFO line's meter.
