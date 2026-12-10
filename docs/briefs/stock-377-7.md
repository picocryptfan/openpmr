# stock-377-7: the speaker amp at a key-up, the stock's DFM mode, Mic/Line Select's codec value, the loader's range rule (static)

Agent: pmr171-dev, Opus high (static reading of the stock against ours). Call budget 55, hard: 40 for reading and tracing, 8 for writing, 7 for checks and the report. Static only. Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026): every claim with its source (file:line, or a stock address and how it was found); inferences marked; what isn't known said so. Written 10 Dec 2026 by the coordinator.

## Why
`docs/reports/stock-377-6.md` (read it whole) left: (1) exp 0 bit 3 ("speaker amp") at a key-up: sitting 1 read it low keyed on FM by CAT, an 8 Dec reading high keyed by mic, ours keeps it high keyed; the next reads are V3.7.2's `0x0805242c`, `0x0805624c`, `0x0806d250`, `0x0806d32c` and their callers. (2) The stock's mode 8, "DFM" (byte `0x2403f5ec`+1 in V3.7.7, set by `0x0804691c`), which alone raises exp 3 bit 3: what the mode is, and whether ours has or needs it (the owner: every stock function, improved). (3) Mic/Line Select (stock item 22): the codec value it writes. (4) The stock update loader's range rule (`STOCK_ANA_PART=boot`).

## Start
Worktree `/home/user/Work/pmr171-wt/stock-377-7`, branch `stock-377-7` (main only; the fork is read only). The images and the method as `docs/briefs/stock-377-2.md` § Start: V3.7.2 the SWD backup's app and V3.7.7 `~/Work/pmr171-re/vendor/PMR-171/firmware-V3.7.7/V3.7.7/FW-NEW.bin`, both through `tools/stock-ana.sh`; listings stay outside the repository and are deleted at the end. Ours by search: the codec set-up, the mode list (`docs/coverage.md`), the expander 0 writes.

## What to read, in this order
1. Item 1: which of those routines runs at a key-up and an unkey, per mode and key source, and what each writes to exp 0 bit 3; reconcile with both readings; the change ours needs (file:line) and the keyed read that confirms it.
2. Item 2: what DFM is (its menu name and strings by address, in your own words; what it sets up on the receive and TX paths), whether ours has a match (`docs/coverage.md`, the mode list), and what adding it would take.
3. Item 3, then item 4.

## Leave alone
Code, `uhsdr/` (read only), `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`, `vendor/`, `swd/`. No device, no `openocd`, no serial port, no build. No unit calibration, DAC, EEPROM or TX IF values. No stock text copied. Scratch under `$CLAUDE_JOB_DIR/tmp/s3777-*`.

## Report
`docs/reports/stock-377-7.md`, at most 40 lines, items in order, each with its sources, what ours needs and what's left; one line each in `docs/stock-firmware.md` where a meaning is settled. Commit and push branch `stock-377-7`. Hand back at most 4 lines.
