# stock-377-9: V3.7.7's addresses for the SWD rows (key map, settings block, SPI4 table, store, flags) (static)

Agent: pmr171-dev, Opus high (static reading of the stock). Call budget 50, hard: 35 for reading and tracing, 8 for writing, 7 for checks and the report. Static only. Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026): every claim with its source (a stock address and how it was found); inferences marked; what isn't known said so. Written 11 Dec 2026 by the coordinator.

## Why
`docs/reports/stock-addrs.md`: `tools/stockaddrs.py` holds V3.7.2's addresses; for V3.7.7 the key map, ts-block offsets (fields from +0x13e are 4 lower, stock-377), the SPI4 table, the store and the flag addresses are not known, so no `tools/swd/run.py` stock row runs on V3.7.7. The next stock sitting (the owner at the radio) runs V3.7.7.

## Start
Worktree `/home/user/Work/pmr171-wt/stock-377-9`, branch `stock-377-9` (main only). The images and the method as `docs/briefs/stock-377-2.md` § Start: V3.7.2 the SWD backup's app and V3.7.7 `~/Work/pmr171-re/vendor/PMR-171/firmware-V3.7.7/V3.7.7/FW-NEW.bin`, both through `tools/stock-ana.sh`; listings stay outside the repository and are deleted at the end. Read first: `tools/stockaddrs.py`, the run.py rows that use it, `docs/reports/stock-377.md` (the ts move) and `stock-377-3.md`. Search `docs/reports/` for each address you're after before tracing it (an earlier report may have it).

## What to do
For each V3.7.2 entry the rows use, its V3.7.7 counterpart, found by matching the code that uses it in both images (the same routine, its literal pool), each with its source; then fill `tools/stockaddrs.py`'s V3.7.7 entries that are settled, leave the rest None, and make the rows that now have what they need run on V3.7.7 (their tests). Read only on both images; no device.

## Leave alone
Firmware code, `uhsdr/`, `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`, `vendor/`, `swd/`. No device, no `openocd`, no serial port, no build. No unit calibration, DAC, EEPROM or TX IF values. No stock text copied. Scratch under `$CLAUDE_JOB_DIR/tmp/s3779-*`.

## Checks and report
`tools/capped.sh python3 -I -m pytest -q tools/swd`: all pass, with the count; each new table entry's test fails with its line taken out. Report `docs/reports/stock-377-9.md`, at most 30 lines: each address with its source, and what's still not known. Commit and push branch `stock-377-9`. Hand back at most 3 lines.
