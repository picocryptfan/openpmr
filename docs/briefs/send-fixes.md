# send-fixes: the hold-review's notes on TX stops, settings acting at once, and include order

Agent: pmr171-dev, Opus high (code that ends or keeps TX). Call budget 45, hard: about 8 for reading, 22 for code and tests, 7 for builds, the last 8 for docs and the report. Items are in priority order: if calls run short, the last ones go undone. Written 30 Nov 2026 13:10 UTC by the coordinator. Building lane, both repositories.

## Why

`docs/reports/hold-review.md` found the FT8 send hold safe to flash, with four notes. A listen-only link can't stop a send; TX lock, region and TX range changed while keyed act only at the next key-up; a panel key that stops a send lets the PC's USB audio out for up to one main-loop pass; and two UHSDR functions in the FT8 glue keep their `int` type only by include order. The owner wants full control from a phone or laptop, and every protection holding in every TX range setting.

## Read only

- `docs/reports/hold-review.md` (37 lines), `docs/reports/send-hold.md` § What changed, `docs/reports/tx-policy.md` (the check order), `docs/working.md` § Builds and tests (the `bool` rule).
- `firmware/oproto/oproto.c` (`oproto_needs_control` and its callers), `firmware/ft8/fx_run.[ch]`, `firmware/txpolicy/`.
- The fork: `pmr171_ft8_glue.c`, `pmr171_txpolicy_glue.c`, `pmr171_txprotect_glue.c`, `RadioManagement_*` key-up and unkey paths in `radio_management.c`, `uhsdr_types.h`; open by function.

## What to do

Worktree `~/Work/pmr171-wt/send-fixes`, branch `send-fixes` here from local `master` (`MAIN_BASE` or later), the fork at its `uhsdr/` on branch `send-fixes` from local `pmr171` (`31519d48` or later); the coordinator makes both and sets the identity.

1. **Stop from any link:** a message whose only effect is to stop or unkey needs no control, as PTT off already doesn't: FT8_SEND action 0, and TEXT_SEND's clear with no text if it only stops. List them in `docs/protocol.md` § control. Host tests: a listen-only link's Stop ends a send; its other FT8_SEND actions still get 4.
2. **TX settings act at once:** when TX lock, region lock, the region or the TX range changes while TX is on from any source (PTT, CAT, the link, VOX, an FT8 send, tune), the TX check runs again at once and TX goes off if it now refuses; a change that still allows the frequency leaves TX on. Use the check `tx-policy` built, without changing its rules or order. Host tests for any pure part; say in the report which entry points call it.
3. **USB audio after a panel-key stop:** free the send's audio on `other` only when that source holds TX (CAT, the link's PTT, VOX), so a plain panel key leaves zeros going out until TX is off. Keep "any panel key stops a send". Host test in `fx_run`'s tests if the logic lives there.
4. **Include order:** a PMR-171 build fails at compile time, not only through `-Wlto-type-mismatch`, when `<stdbool.h>` comes before UHSDR's types header in a fork file (a guard in `uhsdr_types.h` under `PMR171_BOARD`, or a better way you find). If UHSDR's own files trip it, fix the include order there or say why the guard can't hold. The FT8 glue keeps its order.
5. **Report** `docs/reports/send-fixes.md`, at most 40 lines: each item with its tests and commits, the warnings, what a device run would confirm, Next.

## Leave alone

- No device calls. No new config ids. The TX check's rules and order, the hardware bound, the receive-only image's TX refusal, the PA and bias code.
- `link-tidy` runs meanwhile in `firmware/oproto` (the protocol version, a counter, a wrong-side code), `pmr171/` and `web/`: keep your `oproto.c` change to `oproto_needs_control` and its tests, and leave the version alone.

## Checks

On the final commits:
- `make -C firmware check test`; `make -C firmware hamlib`; `~/Work/.venv/bin/python -m pytest -q` in `pmr171/`; the web tests (`node --test web/test/`).
- `tools/build-uhsdr.sh firmware-pmr171`, then `firmware-pmr171-rx`, then `firmware-pmr171-negtest`, one at a time. Before each, run `p=$(pgrep -o -f '^[^ ]*bash [^ ]*build-uhsdr\.sh') && timeout 1500 tail --pid=$p -f /dev/null`. The warnings stay at `tools/warnings-baseline`, or the report names each new one; the layout, EEPROM and pin checks pass.
- Run anything that can loop under `timeout`. Before handing back, list the processes in your worktree and stop yours by pid.
- Small commits, plain one-line messages, no trailers; push each, in both repositories. Keep `docs/reports/send-fixes.md` current from your first commit (a Next line with the exact next step), pushed with your commits.

## Done when

Branch `send-fixes` is pushed in both repositories with the checks passing. Hand back at most 10 lines.

## After

The coordinator merges, then an Opus xhigh read of items 1 and 2 before an image with them is flashed.
