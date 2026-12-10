# stock-377-6: the stock's TX frequency-set call, the speaker amp on a key-up, Mic/Line Select's codec value, the loader's range rule (static)

Agent: pmr171-dev, Opus high (static reading of the stock against ours, TX key-up first). Call budget 55, hard: 40 for reading and tracing, 8 for writing, 7 for checks and the report. Static only. Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026): every claim with its source (file:line, or a stock address and how it was found); inferences marked; what isn't known said so. Written 10 Dec 2026 by the coordinator.

## Why
Left open by stock-377-4, exp-decode, keyup-exp and stock-377-5 (all in `docs/reports/`; read the named sections):
1. Which call of the frequency set's expander writer is the stock's TX one (V3.7.7 `0x0806e09c(c, hz)`: c = 3 at `0x08047734` when byte `0x240185c0` is 0, c = 4 at `0x0804799e`; V3.7.2's `0x0806cfc4`), so whether the stock raises exp 3 bit 3 keyed. Sitting 1 read it 0 in every keyed block on 40 m FM by CAT (exp-decode § 4). Ours never sets it (`firmware/rfpath/`, `rfpath.h:42` says 3 is TX).
2. Exp 0 bit 3 ("speaker amp"): sitting 1 read it low keyed on FM by CAT, an 8 Dec reading high keyed by mic; the key-up switch makes no call of its writer `0x0806d21c` (keyup-exp § 3, which lists the callers not traced). Ours keeps it high keyed.
3. Mic/Line Select (stock item 22, stock-377-5 § 2): the codec value it writes and its readers, and ours' equivalent.
4. The stock update loader's range rule (`STOCK_ANA_PART=boot`, stock-377-5 § Left): what it checks before it writes.

## Start
Worktree `/home/user/Work/pmr171-wt/stock-377-6`, branch `stock-377-6` (main only; the fork is read only). The images and the method as `docs/briefs/stock-377-2.md` § Start: V3.7.2 the SWD backup's app and V3.7.7 `~/Work/pmr171-re/vendor/PMR-171/firmware-V3.7.7/V3.7.7/FW-NEW.bin`, both through `tools/stock-ana.sh`; listings stay outside the repository and are deleted at the end.

## What to read, in this order
1. Item 1: what sets `0x240185c0` (V3.7.7) and its V3.7.2 match, at a key-up and in receive; which of the two calls runs on an HF key-up by mic, by CAT and by TUNE; so whether exp 3 bit 3 is high keyed, per key source. Reconcile with sitting 1's reading.
2. Item 2: the callers of `0x0806d21c` with argument 2 listed in keyup-exp § 3 (V3.7.2): which runs at a key-up and an unkey, per mode and key source, and what it writes to exp 0 bit 3. Reconcile with both readings.
3. Item 3, then item 4 if budget remains.
For each: what ours does (file:line), the change it would take, and the keyed read that would confirm it.

## Leave alone
Code, `uhsdr/` (read only), `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`, `vendor/`, `swd/`. No device, no `openocd`, no serial port, no build. No unit calibration, DAC, EEPROM or TX IF values: ratios and fractions only. No stock text copied. Scratch under `$CLAUDE_JOB_DIR/tmp/s3776-*`.

## Report
`docs/reports/stock-377-6.md`, at most 40 lines: items 1 and 2 first, each with its sources, the change ours needs and the read that confirms it, then items 3-4, then what's left. Commit and push branch `stock-377-6`. Hand back at most 4 lines.
