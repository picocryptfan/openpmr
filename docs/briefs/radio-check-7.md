# radio-check-7: the saved mode frequency across a restart, and merge 20 on the radio, receive only

Agent: pmr171-dev, Opus high (device rows and judging what fails). Call budget 35, hard: 5 for reading, 6 for the script, 17 for device rows, 7 for the report. Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026): each result with its evidence; what a row can't show is said to be not known. Written 10 Dec 2026 by the coordinator.

## Why
radio-check-6 (`docs/reports/radio-check-6.md`) couldn't show that a mode's saved frequency (small-fixes) survives a restart: it didn't reset the radio. Installing a new build restarts it, so the install itself is the restart. Merge 20 adds spkamp-tx (the speaker amp off while keyed: only a key-up shows it; in receive the amp must stay on). The radio runs merge 18's build. The new ELF: `/home/user/.claude/jobs/8d7d82b5/tmp/rc7/merge20-4db98088.elf` (master f648b00f, fork 4db98088: merge 20, built by its merge check, whose host tests are still running; the coordinator tells you if they fail).

## Start
Worktree `/home/user/Work/pmr171-wt/radio-check-7`, branch `radio-check-7` (main only). Read by search: `docs/device-runs.md` § Guards; `docs/reports/radio-check-6.md` and its scripts in `/home/user/.claude/jobs/8d7d82b5/tmp/rc6/` (reuse them); `docs/reports/small-fixes.md` (on master; how the mode frequencies are saved: when a save happens after a change), `git show origin/spkamp-tx:docs/reports/spkamp-tx.md`.

## Rows, in one script under `$CLAUDE_JOB_DIR/tmp/rc7/`
1. **Before the install** (on merge 18's build): put FT8 on a frequency other than its usual one, leave FT8 for USB, and wait until the save has happened (by the way small-fixes says it saves; read the setting ids back over the link). `store-check` valid.
2. **Install** merge 20's ELF: the radio is free (no `openocd`, `fuser /dev/ttyACM0` empty); `tools/swd/run.py flash-boot-test <elf> --write` (never sectors 0, 14, 15 or the serial EEPROM; the store stays); `pmr171_calib_imported` reads 1; `diag` no problems; `store-check` valid.
3. **After the restart**: FT8 comes back on the frequency set in row 1 (pass or fail); then put FT8's frequency back as it was and let it save.
4. **Speaker amp in receive**: exp 0 bit 3 reads 1 (the expander cache by `symbol` or a RAM read, read only) in USB and in FM.
5. **40 m USB receive** and the end state: 3.503 MHz LSB, Hop off, VFO mode, split, RIT and XIT off (read them), "USB control" Allow, `store-check` valid, `diag`.

Receive only: never press PTT, long 1-4, TUNE or hold `.`; no CAT 0x00, 0x07, 0x0C, 0x21, 0x50, 0x51 or 0x65; no key-up of any kind. No flash write but the install; no SWD write at all. No frequency or channel content in anything committed but the FT8 row's pass or fail.

## Leave alone
Code, `uhsdr/`, `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`, `vendor/`, `swd/`. Scratch only under `$CLAUDE_JOB_DIR/tmp/rc7/`.

## Report
`docs/reports/radio-check-7.md`, at most 20 lines: each row pass or fail with its evidence. Commit and push branch `radio-check-7`. Hand back at most 3 lines: the failures first.
