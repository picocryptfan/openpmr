# protect-forced: a test-only image that forces each TX protection refusal (16 Dec 2026)

Brief: `~/.local/state/openpmr/briefs/protect-forced.md` (tx-plan §3 F, tx-protect device row 1). Branch `protect-forced`, stacked on PR #48 (`pa-temp-limit`, base `66ffc7f3`).

## Done
1. `8fd240e5` code:
   - `firmware/txprotect/txpforce.h` (header only): five cases, one per press: PA 71 degC, PA at the user's PA TEMP LIMIT (#48, setting 878), battery 5.50 V, battery 18.01 V, model unset. A case replaces one reading (or the model) before the protection's tick; each refusal shown is recorded for its case (`seen[]`) and moves to the next case. A case only adds a refusal: the other readings stay real.
   - `pmr171_txprotect_glue.c`: under `PMR171_PROTECT_FORCED` only. It is an `#error` without `PMR171_RX_ONLY`, so the image can't key whatever the cases do: the receive-only policy refuses every key-up, and the protection's reason is the one shown (`radio_management.c:1494-1500` asks the protection before taking the policy's reason). The state `pmr171_protect_forced` is a global for an SWD read. The normal build's source differs only by a macro `PROT_MODEL` that expands to `pmr171_rfpath_model`.
   - `tools/build-uhsdr.sh firmware-pmr171-protect`: the receive-only image's flags plus `-DPMR171_PROTECT_FORCED`, the receive-only image's checks (layout, legacy symbols, EEPROM, pins `--full --rx`).
   - `firmware/Makefile`: `build/test_txpforce`, in `test` and its run list.
2. Host test `firmware/test/test_txpforce.c`: the real readings alone allow a key-up (so each refusal is its forced value's); five presses on 40 m and on 2 m each refuse with the expected reason and text, record it, and none switches to TX; the sixth starts again; the user's limit at 50 degC refuses at 50; an unknown PA reading still refuses in the battery cases. No test failed before a fix: the feature is new.
3. tx-plan §2 row 22, written for the runner (docs commit).

## Defaults I chose
- One image, cases in turn per shown refusal, rather than one image per value: one flash for the row.
- A refusal shown for any key request moves the case on (an opctl request that asks the protection counts too).

## Limits found (by the host test)
- The PA within 6 degC of PA TEMP LIMIT keeps the hot state past the two temperature cases, so the 5.50 V case then shows HIGH_TEMP: row 22 needs the PA at least 6 degC under the limit.

## Tests on `8fd240e5`
- `test_txpforce` 0 failed, `test_txprotect` 0 failed (the touched binaries; the full suite is the merge queue's).
- Builds: below.

## Builds
- `firmware-pmr171-protect` on `8fd240e5`: rc 0; flash guard 59 checks 0 failed; layout ok (it fits the floor); legacy symbols, EEPROM and pins `--full --rx` (53 pins, all on the allow-list) ok.
- `firmware-pmr171` on `8fd240e5`: rc 0, 36 warnings, 0 errors; layout FAIL, 65168 B free in bank 1 under the 65536 B floor: expected until PR #64 merges, not fixed here. Its negative tests ok.
- The normal image against the base: compared with `fw-i40h7-pmr171.bin` in the `pa-temp-limit` worktree, built at 04:14 local, before that branch's last merge of `master` (`fd4dfee7`), so not a build of `66ffc7f3`: 17 bytes differ, offsets c9d27-ca503, sizes 1177028 B against 1177028 B. A clean proof needs `firmware-pmr171` built once on `66ffc7f3`; not run (the brief allows one). In source, the normal build differs only by the macro `PROT_MODEL`, which expands to the same token.

## Docs made out of date
None known.

## Round 2: Aram's review of e7b98bc1 (fix-73-1, 16 Dec 2026)
- Merged `origin/master` (78 commits) in `45b1533a`: one conflict, `firmware/Makefile` (this branch's `test_txpforce` beside master's `test_pwrtab`, both kept); `test_txpforce` and `test_pwrtab` pass.
- Point 1 (blocking), `f2d11b33`: under `PMR171_PROTECT_FORCED`, `RadioManagement_Request_TxOn` asks `Pmr171TxProtect_KeyUp()` (main loop only) and tells the links its reason; the receive-only note is noted only when the protection lets the press through, or from an interrupt. `SwitchTxRx` and `Tune` unchanged. The plain receive-only image is unchanged.
- Test: `test_txpforce` now cuts the real `Request_TxOn` out of `radio_management.c` and builds it twice (forced, plain receive only). On e7b98bc1's `Request_TxOn` it fails 17 checks (each press showed nothing, `seen[]` stayed 0xff, the links got the receive-only reason); on `f2d11b33` 0 failed. The glue's `KeyUp` and the showing part of its tick are copied into the test, not built from the glue.
- Also pass on `f2d11b33`: `test_txchain`, `test_txp_glue`, `test_txprotect`, `test_vupower`.
- `tools/build-uhsdr.sh firmware-pmr171` on `f2d11b33`: rc=0, errors=0; bank 1 806500 B used, 111004 B free; layout ok, legacy check ok, the negative tests ok. `firmware-pmr171-protect` was not built in this round.

## Next
The coordinator: build `firmware-pmr171` on `66ffc7f3` and compare with this branch's image if the stamp-only proof is wanted; the owner says whether row 22 needs them at the radio.
