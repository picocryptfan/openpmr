# chanstore-fix-3: chanstore-reread's three fixes and its notes

Agent: pmr171-dev, Opus high (flash reads and a fault path). Call budget 40, hard: items in priority order, the last 10 calls for builds, checks and the report. Written 30 Nov 2026 01:55 UTC by the coordinator. Building lane, after `tx-move-fix`: start from the fork with tx-move-fix merged.

## Why

`chanstore-reread` (`docs/reports/chanstore-reread.md` § Findings) found the first flash safe, with three fixes soon and seven notes. None blocks the first image; they go in the next one.

## Read only

`docs/reports/chanstore-reread.md` (57 lines); the fork files and lines it names; `firmware/chanstore` and its tests.

## What to do

1. Finding 1: probe the config store's boot reads (`uhsdr_flash.c` `pmr171_fw_equals`, `pmr171_fw_blank`) as the channel store's are, so a torn word in sectors 10-11 can't reset the radio at every boot.
2. Finding 2: probe the import's reads of sector 14 (`pmr171_chan_glue.c:82`) before `chanimport_valid` and `chanimport_src` touch it.
3. Finding 3: CAT 0x40 answers a refused save as refused (`cat_dispatch.c:312`), in the stock's error form if the stock has one (search `docs/stock-firmware.md`), else as `cat-trace` says the stock answers a bad command.
4. Note 7: the menu import keeps the waiting saves until it knows it will run.
5. Note 6: TX off first in the fault path, before the count's guarded reads.
6. Note 9: a link-time or build-time check that the image ends below `0x08140000`.
7. Note 5: the count can't wrap to 0.
8. Note 10: check whether the first boot's import skips channels while the radio model is unset; fix it if so, or record the order that makes it safe.
9. Note 4, if calls are left: keep CFSR, HFSR and the stacked PC of the last guarded fault where an SWD read can see them.
Host tests for 1-5 and 7, each failing on the old code. Fork changes under `PMR171_BOARD`.

## Leave alone

No device runs. No change to which sectors anything erases or writes.

## Checks

On the final commits of both repositories: `make -C firmware check test`; `tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-negtest`, one at a time (warning counts 37 and 37, or the report says why); the flash guard and pin checks the build runs.

## Done when

Both branches pushed, `docs/reports/chanstore-fix-3.md` (at most 50 lines) says what each item changed and the commits the checks ran on. Hand back at most 12 lines.

## After

The coordinator runs the merge check; an Opus high read of the fork diff's flash and fault paths before an image with it is flashed.
