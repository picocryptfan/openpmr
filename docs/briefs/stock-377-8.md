# stock-377-8: the update loader's range rule, Mic/Line Select's codec writes, CAT 0x45's bits (static)

Agent: pmr171-dev, Opus high (static reading of the stock against ours). Call budget 55, hard: 40 for reading and tracing, 8 for writing, 7 for checks and the report. Static only. Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026): every claim with its source (file:line, or a stock address and how it was found); inferences marked; what isn't known said so. Written 10 Dec 2026 by the coordinator.

## Why
`docs/reports/stock-377-7.md` § 3, § 4 and § Left (read them) left: the stock update loader's range rule (§ 4: next from `0x08002a00`, `0x08002a80`, `0x08002b3c` and the boot's users of `0x08020000`, `STOCK_ANA_PART=boot`); the codec register writes inside V3.7.7's `0x08035ef8` (MIC), `0x080360d0` (per-source gain) and `0x08035f7c` (§ 3). And `docs/stock-firmware.md`'s 0x45 line: CAT 0x45 sets bits 14-16 of the receive LO's R0, meaning not known (stock-377-5).

## Start
Worktree `/home/user/Work/pmr171-wt/stock-377-8`, branch `stock-377-8` (main only; the fork is read only). The images and the method as `docs/briefs/stock-377-2.md` § Start: V3.7.2 the SWD backup's app (and its boot part for item 1) and V3.7.7 `~/Work/pmr171-re/vendor/PMR-171/firmware-V3.7.7/V3.7.7/FW-NEW.bin`, both through `tools/stock-ana.sh`; listings stay outside the repository and are deleted at the end. Ours by search: `firmware/fwupdate/`, `firmware/codec/`, stock-377-5 § 2's value map, `docs/hardware-reference.md` (the codec and LO chips).

## What to read, in this order
1. The loader: the address range it accepts for an update, what else it checks (size, checksum, version, model), what it does with a file outside the range; what that means for OpenPMR's image and update files.
2. Mic/Line Select: the codec's register writes per source, against ours' codec set-up; the change ours needs, if any (file:line).
3. CAT 0x45: what R0 bits 14-16 are by the LO chip's register map (only if `docs/hardware-reference.md` names the chip and the map's source is known: say which), what the stock does with them, and whether ours needs the command.

## Leave alone
Code, `uhsdr/` (read only), `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`, `vendor/`, `swd/`. No device, no `openocd`, no serial port, no build. No unit calibration, DAC, EEPROM or TX IF values. No stock text copied. Scratch under `$CLAUDE_JOB_DIR/tmp/s3778-*`.

## Report
`docs/reports/stock-377-8.md`, at most 40 lines, items in order, each with its sources, what ours needs and what's left; one line each in `docs/stock-firmware.md` where a meaning is settled. Commit and push branch `stock-377-8`. Hand back at most 4 lines.
