# stock-377-5: the stock's loose ends: Mic/Line Select, the region byte for branch X, CAT 0x25 and 0x45, the loader's range rule (static)

Agent: pmr171-dev, Opus high (static reading of the stock against ours). Call budget 55, hard: 40 for reading and tracing, 8 for writing, 7 for checks and the report. Static only. Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026): every claim with its source (file:line, or a stock address and how it was found); inferences marked; what isn't known said so. Written 10 Dec 2026 by the coordinator.

## Why
The owner: ours emulates every stock function and improves on it. Left open by earlier reads: "Mic/Line Select" (V3.7.7 item 58, `docs/reports/stock-377-4.md` § 4: its byte, readers, and whether ours has the same choice); the stock's region byte `ts+0x5b9` (V3.7.7; V3.7.2 `+0x5bd`), which picks branch X's band index (stock-377-4 § 2) and which ours has no match for, so ours refuses branch X's band index 14-15 (`docs/reports/vu-exp2.md`); CAT 0x25 and 0x45, whose meanings are not known (`docs/reports/cat-unknown.md`); the stock loader's range rule (stock-377-2 § Left).

## Start
Worktree `/home/user/Work/pmr171-wt/stock-377-5`, branch `stock-377-5` (main only; the fork is read only). The images and the method as `docs/briefs/stock-377-2.md` § Start: V3.7.2 the SWD backup's app and V3.7.7 `~/Work/pmr171-re/vendor/PMR-171/firmware-V3.7.7/V3.7.7/FW-NEW.bin`, both through `tools/stock-ana.sh`; listings stay outside the repository and are deleted at the end.

## What to read, in this order
1. **Region byte**: every writer and reader of `ts+0x5bd` (V3.7.2) / `+0x5b9` (V3.7.7): which menu item or setting sets it, its values and their names (from the menu's strings by address, in your own words), and how each maps to ours' region setting (search ours for the region table). The result is a table the vu-exp2 follow-up can code from.
2. **Mic/Line Select**: the menu case (V3.7.2 `0x080418bc`, V3.7.7's match), the byte it sets, its readers (what it switches: codec input, a GPIO or expander bit, a gain), and ours' equivalent or its absence (search ours' settings and the codec set-up).
3. **CAT 0x25** (`0x080582ee`, V3.7.2: sets `ts+0x1e2` bits 7-8 to 3 - d0, then `0x0803e2e8` and `0x0803ed44`) and **0x45** (`0x080587f2`: d0 0-7 to the SPI4 PLL object's +0x23, then `0x0806b7f8`): what those bits and that field select, from their other readers and the menu items that write them.
4. **The loader's range rule** if budget remains: what the stock's update loader checks before it writes (address range, size, a model or version field).
For each: what ours does (file:line) or lacks, and the change it would take.

## Leave alone
Code, `uhsdr/` (read only), `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`, `vendor/`, `swd/`. No device, no `openocd`, no serial port, no build. No unit calibration, DAC, EEPROM or TX IF values: ratios and fractions only. No stock text copied. Scratch under `$CLAUDE_JOB_DIR/tmp/s3775-*`.

## Report
`docs/reports/stock-377-5.md`, at most 40 lines: item 1's table first, then items 2-4, each with its sources and what ours would need, then what's left; and one line each in `docs/stock-firmware.md` where a meaning is settled. Commit and push branch `stock-377-5`. Hand back at most 4 lines.
