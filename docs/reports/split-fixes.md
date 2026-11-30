# split-fixes: send-review-2 notes 5-8, rx2-review's fix before release

Branch `split-fixes` in both repositories. Main `8395115` (code, tests), `d865798` (device-runs doc); fork `ad2e08ca`. Brief: `docs/briefs/split-fixes.md`. 30 Nov 2026.

## Note 8, the mic's PTT: what the trace found
- Before: in `bt_rx`, a mic frame (`04 00 01`, release) that arrived while a KISS, A5 or our frame was open went to that frame's decoder as data. Nothing else unkeys a mic key-up but the release, a link loss line, TX ending (a protection or refusal, `bt_poll`) or the time-out (`tot_ms`, capped at `BT_TOT_CAP_MS`). So a lost release **left TX keyed until the TX time-out**. Confidence high (code read; the new tests failed the same way before the fix: the release was not seen).
- Fix (`btmod.c`, `rel_scan`): every byte, in every state, goes through a small matcher for `04 00 01`; a match unkeys a mic key-up. A gap of `BT_MIC_IDLE_MS` resets the matcher, as a mic frame comes whole. The bytes still go to the open frame too, so KISS data is never altered.
- Why data can't fool it: the matcher can only unkey, and only a key-up the mic made (`unkey` checks `keyed`). KISS data holding `04 00 01` during a mic transmission ends it early: the safe direction. A **press** inside another frame is still not acted on, by design: data can hold `04 00 00`, and acting on it would let a KISS frame key the radio. A press hidden that way keys nothing; the user presses again. This differs from the brief's "no other frame can hide a mic press" on purpose.
- Tests (`test_btmod.c`): a release inside an open KISS, our and an A5 frame each unkeys, and each frame still closes; a press inside a KISS frame keys nothing and the frame is still delivered; a release split by a gap is no release.

## rx2-review: `RCC_RSR`
- `Pmr171Power_HoldEarly` clears the flags (`__HAL_RCC_CLEAR_RESET_FLAGS`, `RMVF`) right after copying `RCC->RSR` into the diag block (fork `ad2e08ca`). Each start now shows only its own reset.
- `tools/swd/run.py` `decode_diag`: a `dim_ticks` that went down between the two reads prints "went down: the image restarted between the reads", not a 4294967xxx rate. Test `test_diag_counter_down_is_a_restart`.
- `docs/device-runs.md` rx-power step 5 says what a restart looks like now.

## Notes 5-7
- Note 5 (fork): `Pmr171Aprs_KissAccess` does nothing with KISS TNC off; `start` uses KISS's TX delay and tail only for KISS sends (`pre_of`, `tail_of`), beacons and link sends keep `APRS_PRE`/`APRS_TAIL`. Tests in `test_aprs_glue.c` after the access bounds check.
- Note 7: the CAT check `protocol.md` §1 asks for, done for `0xC0`: UHSDR's FT-817 EEPROM read (`BB`) and write (`BC`) take an address high byte as P1, and UHSDR reads its own settings at `0x8000` up, so `C0 xx xx xx BB` is a real CAT packet. Every other command's P1 is BCD, a small mode or offset value, or ignored and sent as 0. `kiss_port_wants` now leaves a 5-byte packet ending `BB` or `BC` to the CAT. Tests in `test_kissport.c`. An A5 write split into 64-byte packets was already safe: `pmr_open` holds every later packet for the stock CAT path (`pmr171_cat_glue.c`).
- Note 6 not done (under Next): dropping a stalled frame's rest up to its FEND was written and taken out. The existing test `test_kissport.c:81` ("after the gap the CAT's again") pins the current behaviour, and the change costs a CAT client on the same port its next commands after any stall. That is a trade for the coordinator, not a small change.

## Drop counters (item 4)
- PONG (§2, 0x05) already carries the link's drop counts, but its text says "a client reads all four or none", and the web app parses it. Adding KISS's `idle_drops`, `cut_drops` and the glue's `kiss_drops`/`kiss_ctl_drops`/`kiss_close_drops`/`kiss_rest_drops` there needs a protocol minor version (clients that sent 1.3 get the extra u32s), `protocol.md` and the web app's parser. Not done: the web app was out of scope.

## Checks (main `8395115`/`d865798`, fork `ad2e08ca`)
- `make -C firmware check test`: exit 0, every suite 0 failed (test_kissport 23, test_aprs_glue 87 and 4 rx). `make -C firmware hamlib`: 33 of 33.
- pytest `pmr171/` 35 passed; `tools/swd` 156 passed, 1 skipped; `node --test web/test/` 69 of 69.
- Builds `firmware-pmr171`, `-rx`, `-negtest`: rc 0, 37 warnings each, layout, EEPROM, pin and bool-order checks pass.

## What a device run would confirm
1. Bluetooth mic keyed, a phone sends a KISS frame, release during it: TX drops at once.
2. diag after a pin reset: `RCC_RSR` shows `PINRSTF` alone.

## Next
- Note 6, if the coordinator takes the trade: drain a stalled frame's rest to its FEND (capped at `KISS_ENC_MAX(KISS_MAX)` bytes and the idle gap), and change `test_kissport.c:81`.
- KISS drop counters in PONG under a protocol 1.3, with the web app.
