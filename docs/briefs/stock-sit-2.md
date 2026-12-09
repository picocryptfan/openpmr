# stock-sit-2: a stuck stock key-up ends its RF within about a second, by the stock's own trip actions over SWD

Agent: pmr171-dev, Opus high (the stock keyed with nobody at the radio). Call budget 35, hard: 12 for reading, 15 for the script and its tests, 8 for the plan, checks and report. Static work only. Never guess (a hard rule since 8 Dec 2026): every address and claim with its source. Written 9 Dec 2026 by the coordinator.

## Why
The owner, 9 Dec 2026: "I'm just a little nervous of having tx stuck for 60 seconds". `docs/stock-sitting.md` says "No safe last resort known" past the CAT unkey and the SWD write of `0x240799f5`, and the stock's TX timer (40-60 s, or off) as the only backstop. But the plan's own VSWR-trip row shows how the stock itself cuts the output while keyed: DACs 0, PB1/PA9 low, latch `swrm+0x3d`, "the radio stays keyed with no output". Done by SWD memory writes with the core running (no halt), that is a last resort the stock already relies on.

## Start
Worktree `/home/user/Work/pmr171-wt/stock-sit`, branch `stock-sit`. Read `docs/stock-sitting.md` (the stop, the trip and unkey rows), `docs/reports/stock-sit.md`, and the scripts in `/home/user/.claude/jobs/8d7d82b5/tmp/sit/` (`stocksit.py`, `test_stocksit.py`). The stock trip's code is in the reports the plan cites (protect-trace, -2, -3).

## What to do
1. **Static**: once the trip has run, what in the stock writes the DACs, PB1 or PA9 again while still keyed (an ALC or keying-loop pass, the next key-up only, nothing): address each. Whether the latch `swrm+0x3d` written by SWD holds the output off the same way the stock's own trip does, and what clears it (the unkey, a new key-up). The DAC registers the trip writes (DHR or the hold register) and PB1/PA9's BSRR bits.
2. **The script**: the unkey chain after the time cap or any stop becomes: CAT unkey (up to three tries), then at once if the forward reading hasn't fallen or the TX flag is still set, the SWD byte write of `0x240799f5` = 0 and, in the same openocd call, the trip's own actions (latch, DACs 0, PB1/PA9 low by BSRR), with the core running; then read back that the DAC outputs are 0 and PB1/PA9 are low, and log it. The whole chain from the cap to the trip's writes: say its worst-case time from the script's timings. `--swd-unkey` no longer needed as a flag: the chain always runs. Before keying, in receive: the TX timer setting `ts+0x5b6` set to its shortest (40 s) by SWD and read back, or refuse; the stock's VSWR trip not off (`ts+0x455` not 1) or refuse.
3. **Tests** in the same folder: the chain on made-up readings (CAT works; CAT fails and the SWD route runs; the readback fails and the script says so loudly); each failing with its step taken out. `--dry` prints the chain's openocd commands.
4. **The plan**: replace "No safe last resort known" with what item 1 found and the chain's worst-case RF time; if item 1 finds the stock rewrites the drive while keyed after a trip, say so and what that leaves.

## Leave alone
`firmware/`, `uhsdr/`, `web/`, `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`. `~/Work/pmr171-re` is read only. No device, no `openocd` run against the radio, no serial port, no key-up. Every run through `tools/capped.sh`.

## Checks
The tests pass, and fail with each chain step out. Commit and push the plan; add a `## stock-sit-2` section to `docs/reports/stock-sit.md`, at most 10 lines. Hand back at most 4 lines: the worst-case RF time first.
