# bank1-room: read-only tables out of bank 1 into sectors 8-9, so code can grow again

Agent: pmr171-dev, Opus high (linker placement under the interrupt rule). Call budget 45, hard: 10 for reading, 15 for the moves and checks, 12 for the builds, 8 for the report. Run times on this busy machine: a build 3-6 min; run each long one detached with a summary file and wait on it yourself in calls of at most 280 s. Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026): every claim with its source. Written 11 Dec 2026 by the coordinator.

## Why
Merge 26's full image (`fw-i40h7-pmr171`) leaves 65,696 B free in bank 1: 160 B above the 64 KB floor that `tools/check-pmr171-layout.sh` check 5 enforces (`:95`, `B1_MIN_FREE`); 10-11 Dec's merges used about 3.6 KB. The next code change fails the build. Sectors 8-9 (`.bank2_ro`) have 14,265 B free in the full image. `docs/flash-design.md` § 5 keeps the floor; its design A (code in bank 2, the image into 10-11) is the lasting fix and comes after this job.

## Start
Worktrees `/home/user/Work/pmr171-wt/bank1-room` and its `uhsdr/`, branch `bank1-room` in both. Read by search: `docs/reports/flash-room.md` and `flash-room-2.md` (how tables went to 8-9 and the rules), `docs/flash-design.md` § 1 and § 5, check 5 in `tools/check-pmr171-layout.sh` (:89-130), the `.bank2_ro` section in the linker script, `JS8_BANK2` in `firmware/js8/js8_tables.h` (the pattern), `tools/layout-negtest/bank2-negtest.sh`.

## What to do
1. List the largest read-only objects in bank 1 of merge 26's full ELF (`arm-none-eabi-nm --size-sort -S`, `.rodata` only; the reference ELFs are in `build/`), with each one's readers.
2. Move tables to `.bank2_ro` until the full image has at least 74,000 B free in bank 1 and sectors 8-9 keep at least 3,000 B free. Only data, never code; only tables read solely from the main loop (no reader reachable from a `*_Handler`/`*_IRQHandler` by direct calls or through a pointer you can find), and none read while the store erases or programs. Say for each moved table why its readers qualify. Prefer tables in our own code (`firmware/`, the fork's `pmr171_*` glue) over UHSDR's.
3. The rx image builds and passes too (it may move the same tables).

## Leave alone
The TX path and protections, the calibration code, the stores' logic, `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`, `vendor/`, `swd/`. No device. A file you change that this brief's checks don't name: search the build files and check scripts for its name and run the harnesses found. Scratch under `$CLAUDE_JOB_DIR/tmp/b1r-*`.

## Checks and report
`tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-rx`, one build at a time (rc 0, warnings at most 36, "layout ok", bank 1 and 8-9 free stated, before and after), `tools/layout-negtest/bank2-negtest.sh`, panelsim if a moved table draws (fonts, help texts), and the host tests of each moved table's module (under `tools/capped.sh`). The full `make check test` is the coordinator's. Commit and push after each item. Report `docs/reports/bank1-room.md`, at most 20 lines: each table moved, its size and why its readers qualify; the free space before and after; at the last ~1 KB a day pace, when design A must land. Hand back at most 3 lines.
