# cat-modes: every mode set and read back by CAT and the link, and the TX refusal chain's host test

Agent: pmr171-dev, Opus high (code on CAT, the link and the TX refusal chain). Call budget 70, hard: 12 for reading, 35 for the fixes and host tests, 15 for checks, 8 for the report. Run times on this busy machine: a build 3-6 min, `make -C firmware check test` 30-45 min; run each long one detached with a summary file and wait on it yourself in calls of at most 280 s. Builds go through `tools/build-uhsdr.sh` (it takes the machine's build lock; another job may hold it, so wait). Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026). Written 10 Dec 2026 by the coordinator.

## Why
The owner wants the radio controlled 100% from a phone or laptop (29 Nov and 10 Dec 2026). Open since 9 Dec (to-do item 15; `tx-review-7:docs/reports/tx-review-7.md` items 4-5; `docs/reports/tx-vu-3.md` item 5; `docs/reports/tx-selftest-9dec.md` line 32): setting FM back by CAT after USB failed (`tx-vu-2` was to fix it: say whether it did); the link and CAT drop AM; the link drops NFM; and `radio_management.c`'s TX refusal chain has no host test.

## Start
Worktree `/home/user/Work/pmr171-wt/cat-modes`, branch `cat-modes` in both repositories. Read by search: `firmware/cat/` (the 0x0A mode set and the mode read), the link's mode handling (`firmware/oproto/`, the STATE and STATE_SET rows in `docs/protocol.md`), the fork's glue that turns a CAT or link mode into a radio mode (`pmr171_cat_glue.c`, `radio_management.c`), the reports above.

## What to do
1. **Modes both ways**: every mode the radio has (USB, LSB, CW, CW-R, AM, FM, NFM, WFM, DIGI and the data modes the stock's CAT names, DMR if listed) can be set by CAT 0x0A and by the link, from every other mode, and reads back as set (CAT's read and the link's STATE). A table-driven host test over every pair (from, to) on both routes; each bug fixed; each fix's test fails with the fix out.
2. **The refusal chain**: a host test of `radio_management.c`'s TX refusal order (each TX rule and protection gives its own reason, first match wins, as the code's comments and `docs/reports/tx-review-7.md` say), with the stubs it needs. Code changes only where the test shows a real bug; say which.
3. No device rows: the radio is held by another job. Write in the report the CAT and link frames the coordinator should send on the radio to check item 1 (receive only).

## Leave alone
`firmware/opctl/` and the settings table (another job, usb-control, is changing them), `firmware/txswitch/`, `firmware/txcarrier/`, the calibration code, `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`. Scratch under `$CLAUDE_JOB_DIR/tmp/catm-*`.

## Checks and report
On your final code: `tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-rx` (rc 0, warnings at most 36, layout, pins and legacy guard ok, bank 1 free stated, floor 65,536 B; ELF to `/home/user/Work/pmr171-open-source/build/flash/cat-modes-<fork hash>.elf`), panelsim, `node --test web/test/`, `make -s -C firmware check test FLASH_SRC=/nonexistent`: rc 0 with counts. Commit and push after each item, in both repositories where both change. Report `docs/reports/cat-modes.md`, at most 30 lines: each bug with its cause and fix (file:line), the tests and which failed with the fix out, the frames for the radio check, checks with counts, the ELF. Hand back at most 4 lines.
