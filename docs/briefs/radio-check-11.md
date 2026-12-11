# radio-check-11: the link's encoder steps and KEY_DONE, merge 24 on the radio, receive only

Agent: pmr171-dev, Opus high (device rows and judging what fails). Call budget 40, hard: 6 for reading, 6 for the script, 21 for device rows, 7 for the report. Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026): each result with its evidence; what a row can't show is said to be not known. Written 11 Dec 2026 by the coordinator.

## Why
`link-keys` (`docs/reports/link-keys.md`, read it whole): a link ENCODER frame now moves its full step count at the tune step; KEY_DONE carries its KEY's seq once the key has acted; `run.py symbol` takes `--offset` and `--words`. radio-check-10 (`docs/reports/radio-check-10.md`) found the 500 Hz per frame and the late KEY_DONE. The radio runs merge 23. Merge 24's ELF: `/home/user/.claude/jobs/8d7d82b5/tmp/rc11/merge24-87f8933b.elf` (master 101adbc9, fork 87f8933b).

## Start
Worktree `/home/user/Work/pmr171-wt/radio-check-11`, branch `radio-check-11` (main only). Read by search: `docs/device-runs.md` § Guards and the `symbol` row; radio-check-10's scripts in `/home/user/.claude/jobs/8d7d82b5/tmp/rc10/` (reuse them).

## Rows, in one script under `$CLAUDE_JOB_DIR/tmp/rc11/`
1. **Install** merge 24: the radio is free (no `openocd`, `fuser /dev/ttyACM0` empty); `tools/swd/run.py flash-boot-test <elf> --write` (never sectors 0, 14, 15 or the serial EEPROM; the store stays); `pmr171_calib_imported` 1; `diag` no problems; `store-check` valid.
2. **Encoder steps**: on 20 m USB, read the tune step (`symbol --sym ts --offset 0x190 --words 1`); KEY ENCODER +1, +4, +53, -4: `tune_new` moves that many steps each; near the receive limit it stops there.
3. **KEY_DONE**: after each key, its KEY_DONE carries that KEY's seq, and a STATE_GET sent after it shows the move; a KEY MODE press and release: each KEY_DONE carries its own seq (say the delay seen).
4. **symbol past 64 words**: `--sym ts --offset 0x160 --words 2` reads `ts.digital_mode` (+0x162), set against the mode STATE shows.
5. **The stored dials** (the new read-only row, not merged yet: run it as `python3 /home/user/Work/pmr171-wt/settings-check/tools/swd/run.py settings-read --dials`, read `docs/reports/settings-check.md` on that branch first): after the autosave, VFO A's stored 80 m, 40 m and 20 m dials and modes against `vfo[]` in RAM; key slots print only their state. Then check no dump file is left (the row deletes it).
6. **End state**: 20 m back on its usual frequency; 3.503 MHz LSB, Hop off, VFO mode, split off, RIT/XIT absent or 0, "USB control" Allow, `store-check` valid, `diag`.

Receive only: never press PTT, long 1-4, TUNE or hold `.`; no CAT 0x00, 0x07, 0x0C, 0x21, 0x50, 0x51 or 0x65; no key-up of any kind. No flash write but the install; no SWD write at all. Never print, copy or keep key slot bytes.

## Leave alone
Code, `uhsdr/`, `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`, `vendor/`, `swd/`. Scratch only under `$CLAUDE_JOB_DIR/tmp/rc11/`.

## Report
`docs/reports/radio-check-11.md`, at most 20 lines: each row pass or fail with its values. Commit and push branch `radio-check-11`. Hand back at most 3 lines: the failures first.
