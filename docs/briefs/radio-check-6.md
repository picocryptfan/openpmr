# radio-check-6: merge 18 on the radio, receive only (the channel store's layout 3, the saved mode frequencies, the clock rows, the key slot fix)

Agent: pmr171-dev, Opus high (device rows and judging what fails). Call budget 45, hard: 6 for reading, 8 for the script, 22 for device rows, 9 for the report. Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026): each result with its evidence; what a row can't show is said to be not known. Written 10 Dec 2026 by the coordinator.

## Why
Merges 17-18 added keyslot-fix (one key slot numbering; `tools/swd/run.py store-check`), chan-capacity (the channel store moves to layout 3 at its next copy; a save keeps record and extension together or answers NOT_STORED), and small-fixes (the 16 most recent mode frequencies saved, Daylight time and Clock seconds rows, every clock in the zone, FM's close capped). Each was checked on a computer; this is their receive-only check on the radio. The ELF: `/home/user/.claude/jobs/8d7d82b5/tmp/rc6/merge18-f8fd1c20.elf` (master 702e9835, fork f8fd1c20: merge 18, built by its merge check, whose host tests are still running; the coordinator tells you if they fail).

## Start
Worktree `/home/user/Work/pmr171-wt/radio-check-6`, branch `radio-check-6` (main only). Read by search: `docs/device-runs.md` § Guards; `docs/reports/radio-check-5.md` and its scripts in `/home/user/.claude/jobs/8d7d82b5/tmp/rc5/` (reuse them); `docs/reports/keyslot-fix.md`, and `git show origin/chan-capacity:docs/reports/chan-capacity.md` and `git show origin/small-fixes:docs/reports/small-fixes.md` (their radio rows above all).

## Rows, in one script under `$CLAUDE_JOB_DIR/tmp/rc6/`
1. **Install**: the radio is free (no `openocd`, `fuser /dev/ttyACM0` empty); `tools/swd/run.py flash-boot-test <elf> --write` (never sectors 0, 14, 15 or the serial EEPROM; the store stays); `pmr171_calib_imported` reads 1; `diag` no problems; `store-check` before and after the install (its verdict and the layout it reads).
2. **Channels**: CHAN_SET on three channels with a power step, level and DCS, each read back by CHAN_READ (counts only: each field as sent or not); CHAN_READ of all 1000 at once (in order, CHAN_END last); `store-check` after (layout, verdict). Put each channel back as it was.
3. **Mode frequencies**: pick an FT8 frequency other than its usual one, leave the mode, restart the radio (by SWD reset, nothing written), and read that FT8 comes back on it; put it back.
4. **Clock**: set the zone, Daylight time and Clock seconds rows by the link's settings, read each back and read the main screen's clock text (by the link or a RAM read) against the PC's UTC with the zone applied; put each back.
5. **radio-check-5's rows 2, 6 and 7** (0x42, CAT 0x25, 40 m receive and the end state).

Receive only: never press PTT, long 1-4, TUNE or hold `.`; no CAT 0x00, 0x07, 0x0C, 0x21, 0x50, 0x51 or 0x65; no key-up of any kind. No flash write but the install; no SWD write after it but the reset of row 3. No channel content, frequency, name or key in anything committed: counts only. At the end: 3.503 MHz LSB, Hop off, VFO mode, split, RIT and XIT off, "USB control" Allow, `store-check` valid.

## Leave alone
Code, `uhsdr/`, `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`, `vendor/`, `swd/`. Scratch only under `$CLAUDE_JOB_DIR/tmp/rc6/`.

## Report
`docs/reports/radio-check-6.md`, at most 30 lines: each row pass or fail with its evidence, each failure's likely cause (file:line). Commit and push branch `radio-check-6`. Hand back at most 4 lines: the failures first.
