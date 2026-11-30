# kiss-fix: send-review's four fixes for KISS TNC, and its docs

Agent: pmr171-dev, Opus high (a path that keys TX from a phone or laptop program). Call budget 40, hard: about 5 for reading, 20 for code and tests, 6 for builds, the last 9 for docs and the report. Items are in priority order: if calls run short, the last ones go undone. Written 30 Nov 2026 15:58 UTC by the coordinator. Building lane, both repositories.

## Why

`docs/reports/send-review-2.md` (on this branch's base) found nothing that blocks a flash, but four things to fix before KISS TNC ships. `docs/reports/kiss-tnc.md` lists the docs it left out of date.

## Read only

`docs/reports/send-review-2.md` § Findings 1-4 and its notes, `docs/reports/kiss-tnc.md`, then the code they name: the fork's KISS glue (`glue:` in the review), `pmr171_oproto` (`op:` in the review), `firmware/packet/kissport.[ch]` and their tests.

## What to do

1. **Control (finding 1):** the other port's control is checked again at key-up and on every pass while a KISS send is keyed; a link taking control ends the send and drops the queued frame, counted. Host test.
2. **Port drop (finding 2):** a port closing (USB unplugged, Bluetooth DISCONNECT, the idle drop) ends a KISS send from that port at once and clears its queued frame, counted. Host test for each way a port closes.
3. **Channel hold (finding 3), the coordinator's choice:** KISS keyed time adds up across frames while the gaps between them are under 2 s. When the total reaches the TOT (30 s if the TOT is off), KISS sends stop for 10 s and frames waiting in that time are dropped and counted. A named constant for each number. Host tests: a run of short frames hits the cap; a 2 s gap resets it; the beacon and FT8 are not affected.
4. **USB overflow (finding 4):** when the USB ring drops bytes, the KISS frame being received on that port is dropped and counted, never sent. Host test.
5. **Docs:** `docs/protocol.md` § links (KISS on the same ports, how the split works), the `docs/coverage.md` row, and the settings list (KISS TNC, id 548, default off).
6. **Report** `docs/reports/kiss-fix.md`, at most 35 lines: each item with its tests and commits, the numbers chosen, what a device run would confirm, Next.

## Leave alone

No device calls. `firmware/txpolicy/`, the protocol's message set, the web app. No config ids.

## Checks

On the final commits:
- `make -C firmware check test`; `make -C firmware hamlib`; `~/Work/.venv/bin/python -m pytest -q` in `pmr171/`; `node --test web/test/`.
- `tools/build-uhsdr.sh firmware-pmr171`, then `firmware-pmr171-rx`, then `firmware-pmr171-negtest`, one at a time. Before each build, run `p=$(pgrep -o -f '^[^ ]*bash [^ ]*build-uhsdr\.sh') && timeout 1500 tail --pid=$p -f /dev/null` (a merge check may hold the lock until about 16:30 UTC). The layout, EEPROM, pin and bool-order checks pass; give the warning count as the build summary prints it.
- If the fork worktree's `ft8_lib` or `js8call` folders are empty, fill them from the main checkout's `uhsdr/` as `kiss-tnc` did, without their `.git` files, and commit nothing from them.

## Done when

Branch `kiss-fix` is pushed in both repositories, with the checks passing (worktree `~/Work/pmr171-wt/kiss-fix` from `send-review` at `769d9eb`; fork worktree in its `uhsdr/` from `kiss-tnc` at `4b9dbcbc`). Hand back at most 10 lines.
