# txif-import: the TX IF from the unit's store, and this radio's I/Q path

Brief `docs/briefs/txif-import.md`. Branch `txif-import` in both repositories. No device, no value of this unit here.

## 1. Where the stock keeps settings +0x4c
- Not in the descriptor table at `0x080e6464` (372 rows; none points at `ts+0x4c`). It is loaded by its own call at `0x0804a370`: `0x08049a4e(74, 73, ts+0x4c, 45 000 000, min 12 000, max 200 000 000, reset flag)`. That routine reads id 74 as the high 16 bits and id 73 as the low 16 bits (each through `0x0806e0f8`, the store read), and keeps the default when a read fails, the value is outside min-max, or the reset flag is set. So the stock's load accepts 12 000-200 000 000 Hz; its menu clamps to 45 000 000-200 000 000.
- Ids 73 and 74 sit in the serial EEPROM image our import already reads (588 ids, big-endian u16 at byte 2n).
- Checked against the stock's EEPROM cache (`~/Work/pmr171-re/swd/calib-20261130T024855Z/eeprom-cache.bin`, 1178 bytes, read only) and the seven SWD reads of `0x2405d3ec` (30 Nov, `runs/20261130T03*-tune-*.txt`, all seven agree): **matches**. Scripts: `$CLAUDE_JOB_DIR/tmp/txif-scripts/` (local; they print no value).

Next: item 2, the import.
