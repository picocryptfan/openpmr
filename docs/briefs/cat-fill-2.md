# cat-fill-2: CAT A=B stalls the CAT loop; power off; the power field's scaling; spectrum off

Agent: pmr171-dev, Opus high (control code). Call budget 50, hard: 8 for reading, 22 for the code, host tests and the stock reads, 12 for builds and the device rows, 8 for the report. Run times on this busy machine: a build 3-6 min. The full `make check test` and panelsim are the coordinator's: run only the suites you change and add. Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026). Written 10 Dec 2026 by the coordinator.

## Why
`docs/reports/cat-fill.md` (read it whole): CAT 0x1B d0 2 (A=B) sent no echo within 1 s and the next 0x0B poll got no reply (the radio kept running; cause not known; UHSDR's `UiAction_CopyVfoAB` may block). A CAT client times out on that. Also left: 0x0C power off (the stock's `0x0806d374` not traced), the stock's TX power-bar formula for 0x0B's power field, and spectrum speed's "off" that CAT can't set back.

## Start
Same worktree and branch: `/home/user/Work/pmr171-wt/cat-fill`, `cat-fill` in both repositories (already merged into master once; your commits merge again). Read by search: the A=B path from `cat_dispatch` to `UiAction_CopyVfoAB` and what it calls (a flash or store write, a screen redraw, a wait), the CAT loop's reply order, the stock's 0x1B handling and `0x0806d374` through `tools/stock-ana.sh` (listings outside the repository).

## What to do
1. **A=B**: find where the time goes (by code, and timed over SWD on the radio if the code doesn't settle it: SysTick or the CAT loop's counters, reads only). Fix it so the echo goes out first and no CAT command holds the loop longer than the stock's reply time (say what that is and its source). Host test where the cause can be modelled; the device row shows A=B, then a 0x0B poll answered at once, ten times.
2. **0x0C power off**: as the stock does it (the store saved first, as a power-off by the key does), or say why not.
3. **0x0B power field**: the stock's scaling, from its formula; host test on known values.
4. **Spectrum speed off**: CAT 0x24's value for off, as the stock reads it.

## On the radio
The radio is free (no `openocd`, `fuser /dev/ttyACM0` empty; else wait up to 15 minutes, then report not run). Install with `tools/swd/run.py flash-boot-test <elf> --write` (never sectors 0, 14, 15 or the serial EEPROM; the store stays). Receive only: no CAT 0x00, 0x07 or 0x21, no key-up of any kind; 0x0C last if at all, and only if it saves the store first. Leave "USB control" on Allow and the store valid.

## Leave alone
`firmware/txswitch/`, `firmware/txcarrier/`, the calibration code, `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`. Scratch under `$CLAUDE_JOB_DIR/tmp/cf2-*`.

## Checks and report
On your final code: `tools/build-uhsdr.sh both`, `firmware-pmr171`, `firmware-pmr171-rx` (rc 0, warnings at most the baseline, guards ok), the suites you changed. A new fork call the panel can reach gets a stub in `tools/panelsim/main/stubs.c`. Commit and push after each item. Add `## cat-fill-2` to `docs/reports/cat-fill.md`, at most 15 lines. Hand back at most 4 lines.
