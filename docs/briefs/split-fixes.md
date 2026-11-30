# split-fixes: the open notes from send-review-2 and rx2-review

Agent: pmr171-dev, Opus high (port routing that carries the mic's PTT, and the start-up code). Call budget 40, hard: about 6 for reading, 18 for code and tests, 6 for builds, the last 10 for docs and the report. Items are in priority order: if calls run short, the last ones go undone. Written 30 Nov 2026 16:36 UTC by the coordinator. Building lane, both repositories.

## Why

`docs/reports/send-review-2.md` notes 5-8 and `docs/reports/rx2-review.md`'s fix-before-release item were left open when `kiss-fix` (`docs/reports/kiss-fix.md`) merged. Note 8 may let a Bluetooth mic's PTT release be lost inside a KISS frame; nobody traced whether TX then stays keyed.

## Read only

The two reports' notes, `docs/reports/kiss-fix.md`, `docs/reports/bt-link.md`, `docs/protocol.md` § links. Then the code they name: `firmware/btmod/btmod.c` (about 400-420), `firmware/packet/kissport.c`, the fork's `pmr171_oproto` USB split and APRS/KISS glue, the fork's `pmr171_power_glue.c`, `tools/swd/`'s `diag` row.

## What to do

1. **Note 8, the mic's PTT:** trace what happens when a Bluetooth mic frame (press or release) arrives inside a KISS, A5 or our frame. If a release can be lost so TX stays keyed, fix it so no other frame can hide a mic press or release (your design; say why it can't be fooled by KISS data holding the same bytes), and add host tests: a release inside an open KISS frame, inside an A5 frame, inside ours. If it can't be lost, show why in the report.
2. **rx2-review:** clear `RCC_RSR` (`RMVF`) after `Pmr171Power_HoldEarly` reads it; the `diag` row shows a counter that went down between its reads as a restart, not a huge tick count (pytest case); step 5 of the rx-power plan in `docs/device-runs.md` says what a restart looks like now.
3. **Notes 5-7:** KISS commands take effect only with KISS TNC on, and set KISS's own channel access, never the beacon's or a link send's; a USB packet starting with `0xC0` gets the same CAT check `protocol.md` § 1 asks for on `0xC3`; a stall inside a KISS frame drops the rest of that frame rather than passing it to the CAT, if that costs little (else under Next). Host tests for each change.
4. **Drop counters:** if the protocol already has a record that carries counters, add KISS's drops there (no new message types); otherwise say under Next what it would take.
5. **Report** `docs/reports/split-fixes.md`, at most 35 lines: each item with its tests and commits, what note 8's trace found, what a device run would confirm, Next.

## Leave alone

No device calls. `firmware/txpolicy/`, the web app, config ids. The kept image `build/flash/rx-5580785f.elf` (never rebuild or overwrite `build/flash/`).

## Checks

On the final commits:
- `make -C firmware check test`; `make -C firmware hamlib`; `~/Work/.venv/bin/python -m pytest -q` in `pmr171/`; `python3 -I -m pytest -q tools/swd`; `node --test web/test/`.
- `tools/build-uhsdr.sh firmware-pmr171`, then `firmware-pmr171-rx`, then `firmware-pmr171-negtest`, one at a time. Before each build, run `p=$(pgrep -o -f '^[^ ]*bash [^ ]*build-uhsdr\.sh') && timeout 1500 tail --pid=$p -f /dev/null`. Warnings stay 37; the layout, EEPROM, pin and bool-order checks pass.
- If the fork worktree's `ft8_lib` or `js8call` folders are empty, fill them from the main checkout's `uhsdr/` without their `.git` files, and commit nothing from them.

## Done when

Branch `split-fixes` is pushed in both repositories, with the checks passing (worktree `~/Work/pmr171-wt/split-fixes` from master `9447631`; fork worktree in its `uhsdr/` from `pmr171` at `0095d604`). Hand back at most 10 lines.
