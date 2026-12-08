# st-pack: the settings table's strings stored once, at their own length

Agent: pmr171-dev, Opus high (settings in the image and on the link). Call budget 45, hard: 6 for reading, 27 for the change and its tests, 12 for the builds and the report. Never guess (a hard rule since 8 Dec 2026). No device, no `openocd`, no USB serial port, no key-up. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Why

Sectors 8-9 (read-only tables) have 7,911 B free on master 3841afd1 (31,611 on test.8): `st_table` grew from 21,056 B to 46,624 B with menu-out's rows, about 188 B a row, most of it fixed-width text (`help[120]`, `label[24]`, `unit[5]`, `zero[8]` in `st_entry_t`; `st_help_t` and `st_opt_t` lists at 120 and 24 B a line). The next feature that needs sectors 8-9 (the JS8 word list's cap) would not fit.

## Start

Worktree `/home/user/Work/pmr171-wt/st-pack`, branch `st-pack` in both repositories (main 3841afd1, fork 2f551c29). Read `firmware/settings/settings.h` and `settings.c` by ranges, then every user of `st_table`, `st_entry_t`, `st_help_t`, `st_opt_t` (grep `firmware/`, `tools/panelsim/`, `tools/`, `web/`, the fork's `drivers/pmr171/`), and how the link's settings descriptor is built from the table.

## What to do

1. Store the label, unit, zero text, help and the per-choice option and help lists as `const char *` to strings of their own length (or one packed string pool, if smaller; say which and why), every row's text unchanged byte for byte. Widths that callers relied on (a fixed `ST_*_W`) become a length limit the rows check or a test enforces instead.
2. The proof nothing changed: before your edit, dump every row's text fields and the link's settings descriptor (as the radio would send it) from the host build to a file under `$CLAUDE_JOB_DIR/tmp/stp-*`; after, the same dump compares equal. Keep that dump as a test if it's cheap.
3. Sizes: `st_table` and the lists before and after (`arm-none-eabi-nm -S`), sectors 8-9 free and bank 1 free before and after.

TX Lock's default and the TX range's default stay; every protection holds; store ids and format unchanged; saved values untouched; the link protocol's bytes unchanged.

Leave `STATUS.md`, `README.md`, `CHANGELOG.md` alone. Scratch under `$CLAUDE_JOB_DIR/tmp/stp-*`. Every run through `tools/capped.sh`. Checks: `tools/build-uhsdr.sh firmware-pmr171` and `tools/build-uhsdr.sh firmware-pmr171-rx` (rc 0, warnings at most 36 each, layout, legacy and pin checks ok, bank 1 and sectors 8-9 free stated; ELF to `/home/user/Work/pmr171-open-source/build/flash/st-pack-<fork hash>.elf`, checked to exist), `test_settings`, `test_menuwalk`, `test_uiapps` (from `firmware/`), panelsim scenes that draw Settings (name them), `node --test web/test/`, the rows check and its negatives. The coordinator runs the whole panelsim and `make check test`. Commit and push after each step, in both repositories where both change. Report `docs/reports/st-pack.md`, at most 15 lines. Hand back at most 3 lines. Written 8 Dec 2026 by the coordinator.
