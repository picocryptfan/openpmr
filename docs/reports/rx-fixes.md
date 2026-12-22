# rx-fixes: CAT 0x23 and 0x24 read-back, and the receive runner's fixes (21 Dec 2026)

Brief `rx-fixes` (the coordinator's, 21 Dec 2026), from `rx-diag` (`docs/reports/rx-diag.md` on `usb-run-2` eb4a6a7a). No radio, no firmware build.

## What the stock does (checked in the stock app, `tools/stock-ana.sh`, SWD backup)
- 0x23 (`0x08058258`): stores `ts+0x148` = 21 - clamp(d0, 1, 20) (`rsb #0x15` at `0x08058266`). 0x2E byte 15 reports 21 - `ts+0x148` (`bw-cat-trace.md:32`). So the stock reads back the clamped d0: the firmware was wrong, not the runner.
- 0x24 (`0x0805829c`): 31 - clamp(d0, 1, 30) (`rsb #0x1f` at `0x080582aa`); 0x2E byte 16 reports 31 - stored. So the stock reads 31 and 32 back as 30. Ours keeps 0x24 d0 31 as off (cat-fill-2), and the stock's report rule on off (speed 0) gives 31.
- `rx-panels.md:32` gives 0x23's store as clamp(d, 1, 20) and 0x24's as clamp(d, 1, 30): it misses the `rsb` in both. Not corrected here (docs made out of date, below).

## Done
1. Firmware, branch `rx-fixes` (from `origin/master` 68c7a0ff). Pure functions in `firmware/cat/cat_dispatch.c`: `cat_ref_level`, `cat_p_ref` (0x2E byte 15), `cat_spec_speed` (0x24 d0 to the speed, used by `cat_ctl_map`), `cat_p_spec_speed` (byte 16); the glue's three lines call them.
   - 7c4a5543: the functions with the old formulas unchanged, and the host tests with the stock's values. `test_cat` on 7c4a5543: 29 checks failed (`test_cat.c:869` x23, `:873` x4, `:876`, `:877`).
   - c28d5479: the fix. Byte 15 reports the level as set (1-20). 0x24: d0 31 is off (reads 31), any other d0 is clamped to 1-30 as the stock does (32 reads 30, 0 reads 1); byte 16 is 31 - speed for 0-30.
2. Runner, branch `usb-run-2`, d7aa7ef8 (`tools/usbctl/usbctl.py`, `test_usbctl.py`):
   - R8 LOG_GET: ERROR 1 passes when the last HELLO_ACK's cap bit 7 is clear (noted "no log: cap bit 7 clear"), fails when set. `Ctx.link` keeps the caps.
   - The first CAT session after a link session reads 0x2E first (`cat_settle`), at most 5 tries of 1 s; a retry is recorded "answered on try N" (ok blank), and no answer is a fail "gave up". Skipped when a row's CAT list leaves out 0x2E.
   - `level_read`: 0x24 d0 past 31 reads 30 (was 31), to match the stock's clamp in the firmware fix.
   - Tests: `test_level_model` (0x23, 0x24), `test_r8_log_get_error_1_needs_cap_bit_7_clear` (2), `test_cat_after_link_session_retried` (3). The fake radio gains caps, a LOG_GET ERROR 1, and a count of CAT frames lost after a link closes. These tests were not run on the runner before its fix.

## Defaults chosen
- 0x24 d0 32 reads 30 (the stock's clamp), not 31 (ours' off); only d0 31 exactly is off. 0x24 d0 0 gives speed 30, as the stock.
- 5 tries for the 0x2E read after a link session.

## Tests
- On c28d5479: `test_cat` all passed; `test_catmode` 1680 pairs, 0 failed; `test_catfreq_glue`, `test_catptt_glue`, `test_modekey_glue` ok (every binary that links `cat_dispatch.c` or the CAT glue). No full suite, no firmware build (the coordinator builds).
- On d7aa7ef8: `tools/usbctl/test_usbctl.py` 103 passed, 8 skipped, 0 failed.

## Docs made out of date
- `docs/reports/rx-panels.md:32` (stores for 0x23 and 0x24, see above); `docs/reports/cat-fill.md:8` ("the 0x2E echo sends `0x15 - level`") and `:33` ("0x2E byte 16 reads off as 0"); the `pmr171_cat_glue.c` comment at the 0x23 case is still right.

## What the radio re-run should show (rows R6, R8, with this firmware and runner d7aa7ef8)
1. R6 0x23: every value reads back as set (0 as 1, 21 as 20); the restore puts back the start level.
2. R6 0x24: 1-30 as set, 31 reads 31 (off), 32 reads 30, 0 reads 1.
3. R6 RIT 0x29 and XIT 0x2A d0 0 echo; any "answered on try N" line in the CSV means the first CAT frame after a link session was lost on the radio (rx-diag finding 3).
4. R8 LOG_GET: ERROR 1 recorded as a pass with "no log: cap bit 7 clear".

## Not known
- Whether the on-screen direction of our REF level matches the stock's (ours stores the level, the stock 21 - level; `cat-fill.md:8` says the scale is not checked on the device).
- Whether `Pmr171UiApps_RowSet(ST_R_SPEC_SPEED, 0)` stores 0 (rx-diag finding 2, not checked).
- The NOR JEDEC read (rx-diag finding 5): not in this brief.

## Next
- The coordinator builds `rx-fixes` and runs R6 and R8 on the radio with runner d7aa7ef8.
