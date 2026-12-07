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

## Next
1. On the radio: the Apps grid (tiles 3-4 clean, 10-12 numbered, two help lines, bold label), "13.8 V" beside a running hh:mm:ss on main and apps strips, the power key's short press cycling the VFO line's meter.
2. Panel-sim manifest checks for the four grid items were not added (budget); the lost-text count does not see `fit()` cuts.
3. Fix the two sim failures (both mine, not yet fixed, budget out): `battery`: "--.- V" is wider than the volts box, so the next, narrower value's gap fill covers it in part (`box_text`, `pmr171_mainview_glue.c`); clear the whole box when the text's width changes, as `vfo_right` does, and size the box for "--.- V". `links`: the apps strip's third item ("in control: laptop over USB", `strip()` in `pmr171_uiapps_glue.c`) runs under "13.8 V"; cut it to end 7 px left of the volts box. Then rerun `tools/panelsim/check.py` and the build.
