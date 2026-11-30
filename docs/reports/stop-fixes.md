# stop-fixes: fixes-review's A and B, and the include-order hole (D)

Job of 30 Nov 2026 (brief `docs/briefs/stop-fixes.md`). Base `d2a9cb9`, fork `7af89e9a` (no fork change: the fork branch `stop-fixes` is the base, pushed as asked).

## Items

1. **A, PC audio after a PTT press stops a send** (`cb370b1`). Fixed in `fx_run`, not the glue, so the host test covers it: `fx_run_tick` records `unkeyed` (its last action was `FXR_UNKEY`), and `fx_run_audio_free` doesn't free on `pending` in that pass. The unkey's `Request_TxOff` clears the PTT request it saw, so that `pending` is stale. `other_tx` still frees at once (CAT, link PTT, VOX, tune take TX over), and a PTT request in a later pass frees as before. Re-reading `ts.ptt_req` in the glue would have left the rule untested on the host. The old `test_fxrun` "pending over ours" asserted the bug (freed in the unkey pass); it now asserts silence. New checks: "PTT press: silence in the unkey pass", "silence while TX is still on", "freed once TX is off", "a later PTT request gets its audio". The first fails on the old code (it returned true for `pending` 1).
2. **B, TEXT_SEND exemption** (`0999af9`). `oproto_needs_control`: only `flags == OPROTO_TS_CLEAR`, `len` 0, target 1-3 skips control. `test_oproto`: clear plus send-now and clear plus bit 2 from a listen-only link get ERROR 4; direct checks show the plain clear needs no control, and target 0, target 4, clear plus send-now and clear plus bit 7 need it. The old rule let the last four through. `docs/protocol.md` §2 and the TEXT_SEND row say so (`815b611`).
3. **D, include order** (`a95abd1`, `073652c`). `tools/check-boolorder.py`, run by `build-uhsdr.sh firmware-pmr171` as `boolscan` after `boolorder`: it takes the image's compile commands from `make -B -n`, re-runs each PMR-171 file (`drivers/pmr171/` and this repository's `firmware/`) with `-fsyntax-only -H`, and fails a file that reads a UHSDR header using `bool` after `<stdbool.h>`. Headers in `drivers/pmr171/` are left out. Negative case: a file with `uhsdr_types.h`, `<stdbool.h>`, `uhsdr_board.h` must be flagged. The first version counted every UHSDR header and flagged `pmr171_ft8_glue.c` and `pmr171_dec_glue.c` for ST USB headers that use no `bool`. `073652c` counts only headers that use `bool`, prototypes included, since an `int` against a `_Bool` argument breaks the call too.

## Checks

- Host, on `a95abd1`: `make -C firmware check test` with no failure lines (test_fxrun 128 checks, 0 failed; oproto 0 failed); `make hamlib` rc 0; `pmr171/` pytest 35 passed.
- Images, on `a95abd1` with fork `7af89e9a`: `firmware-pmr171` and `firmware-pmr171-rx` built, warnings 37 each, so no new ones. Layout, EEPROM, pins, SAI and both `boolorder` checks ok. The first build's rc was 1 only because the first include-order check flagged the two files above.
- `073652c` changes only `check-boolorder.py`: run alone with the `firmware-pmr171` flags it gives 87 PMR-171 files, 0 failing, negative test ok. The image wasn't built again.

## Next

- Leave out of a check: our own `drivers/pmr171/` headers after `<stdbool.h>`. A glue header with `bool` in a struct, read after it in one file and before it in another, would also get two layouts. Extend the check to them when one gets such a struct, or now if the coordinator wants it.
- Device: during a send with a PC tone playing, press the PTT line. TX should go off with no tone on the air (the owner's OK for the key-up).
- Not run: `firmware-pmr171-negtest`.
