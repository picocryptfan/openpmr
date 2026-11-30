# chanstore-reread: an independent read of the channel store's fixes before the first flash

Agent: pmr171-dev, Opus xhigh. Call budget 35, hard, read only (one throwaway worktree for item 6): about 20 for the reading, 8 for the checks, the last 7 for the report. Written 30 Nov 2026 01:02 UTC by the coordinator. Owner's rules: no flash write without the owner's OK in the thread and a tested restore; our firmware never erases or writes flash sectors 0, 14 or 15, or the serial EEPROM (`CLAUDE.md`).

## Why

The first flash of any fork `pmr171` image runs the first-boot import, which writes sectors 12-13. `chanstore-review` found nine problems; `chanstore-fix` (merged: master `09121de`, fork `eac281ac`) fixed them and added a boot read probe, an MPU rule for bank 2, a fault path (IWDG, TX pins to RX, a no-init counter) and a layout rule. Code that runs before anything is on the screen, on a radio whose only way back is SWD, gets a read that isn't the author's before anything is flashed.

## Read only

- `docs/reports/chanstore-review.md` (the findings), `docs/reports/chanstore-fix.md` (all), `docs/briefs/chanstore-fix.md`.
- `firmware/chanstore/` and its tests; in the fork, the files `git -C uhsdr diff --stat 35e71fb0...eac281ac` lists.
- `docs/hardware-reference.md`, the flash map (search "sector 14").

## Check

1. Never-write: from the code, not the comments, show that no path (import, copy, compaction, layout rule, fault path) can erase or program sectors 0, 14 or 15 or touch the EEPROM. List every erase and program call with its address bound.
2. The boot read probe: the FAULTMASK, BFHFNMIGN and DBECCERR sequence; what happens on a double-ECC error in sector 12 or 13, in 14 (the import source) and in a half-written word; that the MPU region covers exactly bank 2 and that no stale cache line can be read after an erase.
3. The fault path: its order; that `0x2001FF00` overlaps no stack, section or anything UHSDR zeroes; that after three faults the store is closed and the radio still boots to RX. For each chip fact in the report's "Chip facts still unchecked": what happens if it's wrong, and the cheapest device check that settles it (an SWD read; no flash write).
4. The layout rule and the import: our magic with a good CRC is never erased; another layout opens read only; import runs only with no magic; a corrupt or out-of-range stock record is refused.
5. Save errors and wear: the CAT 0x40 refusal, OP_ERROR 10, "not saved" on screen, the ninth save refused, identical saves skipped; recompute the 9,121 erases figure.
6. Tests: copy the new chanstore tests into a worktree at master `859e3e8` (`~/Work/pmr171-wt/chanstore-reread-old`, removed after), run them there and record which fail. A test that passes on the old code tests nothing.
7. Size: `arm-none-eabi-size` on the firmware-pmr171 ELF of the coordinator's last merge check (under `build/uhsdr/`); record text, data and bss.

## Out

`docs/reports/chanstore-reread.md`, at most 80 lines: each finding with its weight (blocks flashing, fix soon, note), file and line, and the failure it causes; a go or no-go for the first flash with its conditions; the chip-fact device checks as numbered steps. No code changes: findings go to a fix job.

## Rules

Worktree `~/Work/pmr171-wt/chanstore-reread`, branch `chanstore-reread` from `origin/master`; report commits only, pushed each time. Hand back at most 12 lines.
