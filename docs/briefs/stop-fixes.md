# stop-fixes: fixes-review's A and B, and the include-order hole

Agent: pmr171-dev, Opus high (unkey and audio paths that run on the radio). Call budget 30, hard: about 5 for reading, 14 for code and tests, 5 for builds, the last 6 for the report. Items are in priority order: if calls run short, the last ones go undone. Written 30 Nov 2026 13:58 UTC by the coordinator. Building lane, both repositories.

## Why

`docs/reports/fixes-review.md` found nothing that blocks a flash of the send-fixes image, but two things to fix before release (A, B) and a hole in the `<stdbool.h>` guard (D).

## Read only

`docs/reports/fixes-review.md` § Findings (A, B, D), `docs/reports/send-fixes.md`. Then the code they name: `firmware/ft8/fx_run.[ch]` and `test_fxrun`, the fork's `pmr171_ft8_glue.c` (`send_tick`, about 250-290), `firmware/oproto/oproto.c` near 705 and `test_oproto`, `tools/build-uhsdr.sh` (search `boolorder`).

## What to do

1. **A:** after a PTT line press stops a send, the PC audio stays off until TX is really off: never free the audio in the pass that returns `FXR_UNKEY` (or re-read `ts.ptt_req` after the switch; your call, say why). A `test_fxrun` case: `other` 0, `pending` 1, `tx_on` 1 while keyed, audio not freed in that pass and freed once TX is off.
2. **B:** the TEXT_SEND exemption in `oproto.c` allows only `flags == OPROTO_TS_CLEAR` with a valid target and no text; anything else needs control. `test_oproto` cases: the plain clear passes without control; clear plus send-now, a bad target, and an unknown flag bit are refused without control.
3. **D:** a check in `tools/build-uhsdr.sh` (beside `boolorder`) that no PMR-171 fork file includes `<stdbool.h>`, directly or through a header, before a UHSDR header that has `bool` in a struct, from the compiler's `-H` output or the dependency files; with a negative case like `boolorder`'s. If it costs more than about 6 calls, write the plan under Next instead.
4. **Report** `docs/reports/stop-fixes.md`, at most 30 lines: each item with its tests and commits, the warnings, Next.

## Leave alone

No device calls, no config ids, `firmware/txpolicy/`. `web-drops` runs in `web/` and `aprs-tx` adds APRS send glue in its own fork files: keep out of `firmware/packet` and any new APRS glue.

## Checks

On the final commits:
- `make -C firmware check test`; `make -C firmware hamlib`; `~/Work/.venv/bin/python -m pytest -q` in `pmr171/`.
- `tools/build-uhsdr.sh firmware-pmr171`, then `firmware-pmr171-rx`, one at a time. Before each build, run `p=$(pgrep -o -f '^[^ ]*bash [^ ]*build-uhsdr\.sh') && timeout 1500 tail --pid=$p -f /dev/null` (a merge check may hold the lock until about 14:20 UTC). Warnings stay 37, or the report names each new one; the layout, EEPROM, pin and bool-order checks pass.

## Done when

Branch `stop-fixes` is pushed in both repositories, with the checks passing (the worktrees and base commits are in the start message). Hand back at most 8 lines.
