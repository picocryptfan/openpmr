# send-hold: hold TX on through an FT8 or FT4 send, and no PC audio at the unkey

Agent: pmr171-dev, Opus high (the PTT hold, a path that keys TX with no hand on the radio). Call budget 40, hard: about 6 for reading, 14 for code and tests, 10 for the builds, the last 10 for the checks and the report. Items are in priority order: if calls run short, the last ones go undone. Written 30 Nov 2026 11:42 UTC by the coordinator. Building lane, both repositories.

## Why

`send-review` (its report: `git show origin/send-review:docs/reports/send-review.md`, 23 lines) found that nothing holds TX on during a send: the PTT handler runs every 10 ms, on the PMR-171 `Board_PttDahLinePressed()` is always false, and the send is counted neither in `CatDriver_CatPttActive()` nor in `Pmr171Vox_Holding()`, so TX drops 30-40 ms after key-up and the run stops with code 3. Its finding 2: at a stop, `tx_audio = 0` is set before TX is off, so the PC's USB audio can pass for one main-loop pass.

## Read only

- That report, all of it; `docs/reports/ft8-tx.md` § Items and § Device run; `docs/reports/settings-tx.md` for how VOX's hold was added.
- `firmware/ft8/fx_run.[ch]`; the fork's FT8 glue, the VOX glue (`Pmr171Vox_Holding` and where the PTT handler reads it), the PTT handler's 10 ms block in `drivers/ui/ui_driver.c`, the TX protection's key request, `RadioManagement_Request_TxOff`. Open by function.

## What to change

Worktree `~/Work/pmr171-wt/send-hold`, branch `send-hold` here from local `master` (`c87c4c6` or later), the fork at its `uhsdr/` on branch `send-hold` from local `pmr171` (`489cf871` or later) (the coordinator makes both and sets the commit identity). Fork changes under `PMR171_BOARD`.

1. **The hold:** while a send is keyed (from its key-up until its unkey), the PTT handler keeps TX on, through a hold term beside VOX's, and the TX protection's key request counts it too if it needs to (read it and say which). The hold ends at once on Stop, the watchdog, a link drop, a protection trip, the TOT and a refused key-up, as VOX's does; a trip or TOT clears the send so it doesn't key again by itself. Host tests on whatever is pure (fx_run's "keyed" state across each stop).
2. **The unkey order:** at a send's stop, TX goes off before the TX audio source leaves the FT8 tone path (silence until then), so no PC audio passes. A host test if a pure part shows the order.
3. **Receive-only image:** with `-DPMR171_RX_ONLY` the hold term isn't there (or is constant false); `nm` shows no `fx_tx_` symbols.
4. **Report** `docs/reports/send-hold.md`, at most 40 lines: each item with its tests and commits, the warnings, what a device run would confirm (with the owner at the radio, into a dummy load: a CQ holds TX for the whole slot and unkeys at its end; Stop unkeys at once), Next.

## Leave alone

- No device calls, no `openocd`. No config ids. The TX check and its order, `firmware/txpolicy`, the hardware bound, the PA and bias code.
- `send-web` runs in `web/` meanwhile: keep out of it.

## Checks

On the final commits:
- `make -C firmware check test`; `make -C firmware hamlib`; `~/Work/.venv/bin/python -m pytest -q` in `pmr171/`; `~/Work/.venv/bin/python -I tools/panelsim/check.py`.
- `tools/build-uhsdr.sh firmware-pmr171`, then `firmware-pmr171-rx`, then `firmware-pmr171-negtest`, one at a time. Before each build, run `p=$(pgrep -o -f '^[^ ]*bash [^ ]*build-uhsdr\.sh') && timeout 1500 tail --pid=$p -f /dev/null` (the coordinator's merge check may hold the lock). The warning counts stay 37, or the report names each new one; the layout, EEPROM and pin checks pass.
- Small commits, plain one-line messages, no trailers; push each, in both repositories (`git push -u origin send-hold` the first time).
- Running record: write `docs/reports/send-hold.md` at your first commit and keep it current, committed and pushed inside a command you run anyway.
- Past about 150k tokens of context with work left: commit, push, list what's left in the report and stop.

## Done when

Branch `send-hold` is pushed in both repositories with the checks passing. Hand back at most 8 lines.

## After

The coordinator merges; a short Opus xhigh read of the hold before any image with sending is flashed.
