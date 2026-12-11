# radio-check-12: the first link turn tunes, settings-read, Hamlib's rigctl keeps the mode, merge 25 on the radio, receive only

Agent: pmr171-dev, Opus high (device rows and judging what fails). Call budget 45, hard: 7 for reading, 7 for the scripts, 23 for device rows, 8 for the report. Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026): each result with its evidence; what a row can't show is said to be not known. Written 11 Dec 2026 by the coordinator.

## Why
Merge 25 adds `encoder-fix` (`docs/reports/encoder-fix.md`: a knob turn that closes the linked view now tunes; `pmr171_linkdiag` counters from `encoder-first.md`), `settings-read` (`settings-check.md`) and V3.7.7's addresses (`stock-377-9.md`, tools only). radio-check-11 lost the first link turn after 0.3 s; dial-fix-3 made a CAT frequency set keep the mode, never tried with a real client. The radio runs encoder-first's receive-only image (fork 3d060932). Merge 25's ELF: `/home/user/.claude/jobs/8d7d82b5/tmp/rc12/merge25-cf181bcc.elf` (master 17b9e87d, fork cf181bcc).

## Start
Worktree `/home/user/Work/pmr171-wt/radio-check-12`, branch `radio-check-12` (main only; based on master, so `tools/` has `symbol --offset` and `settings-read`). Read by search: `docs/device-runs.md` § Guards and its **Audio muted** paragraph; `docs/reports/radio-check-11.md`, `link-keys-2.md`, `encoder-first.md` and their scripts in `/home/user/.claude/jobs/8d7d82b5/tmp/rc11/` (reuse them, pointing at this ELF); `docs/reports/hamlib-check.md` and `tools/catsim/` (rigctl -m 40001 on the host harness).

## Rows, in one script under `$CLAUDE_JOB_DIR/tmp/rc12/`
1. **Install** merge 25: the radio is free (no `openocd`, `fuser /dev/ttyACM0` empty); `tools/swd/run.py flash-boot-test <elf> --write` (never sectors 0, 14, 15 or the serial EEPROM; the store stays); `pmr171_calib_imported` 1; `diag` no problems; `store-check` valid; the speaker volume read (it should still be 0).
2. **First link turn after 0.3 s**: on 20 m USB, the link open, 0.3 s or more, then turns 4, 4, 1, 1, 2, 4, 3: each moves its count, each KEY_DONE inside 30 ms; `pmr171_linkdiag` read before and after (no `drop_take`). Twice, in new link sessions.
3. **settings-read**: `--dials` after the autosave: VFO A's 80, 40 and 20 m dials and modes match `vfo[]` in RAM; key slots show only their state; no dump file left.
4. **Hamlib**: first on the host harness (`tools/catsim/`), list every CAT frame `rigctl -m 40001` sends for this row's commands, its open and close included; go on to the radio only if every one is in 0x09, 0x0A, 0x0B or the reads rc5lib's `CAT_OK` holds (never 0x07, 0x0C, 0x00, 0x21, 0x50, 0x51, 0x65 or 0x1C). Then on the radio (the link closed first): from 80 m LSB, `F 14230000` then `m`: LSB kept; `M USB 0`, `m`: USB; `F 7074000`, `f`, `m`. Each with the radio's STATE read after by the link.
5. **End state**: 20 m and 40 m's memories back on their usual frequencies; 3.503 MHz LSB, Hop off, VFO mode, split off, RIT/XIT absent or 0, "USB control" Allow, `store-check` valid, `diag`, **speaker volume 0** (`docs/device-runs.md` § Audio muted).

Receive only: never press PTT, long 1-4, TUNE or hold `.`; no rigctl `T`, `set_powerstat` or split; no CAT 0x00, 0x07, 0x0C, 0x1C, 0x21, 0x50, 0x51 or 0x65; no key-up of any kind. No flash write but the install; no SWD write at all. Never print, copy or keep key slot bytes.

## Leave alone
Code, `uhsdr/`, `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`, `vendor/`, `swd/`. Scratch only under `$CLAUDE_JOB_DIR/tmp/rc12/`.

## Report
`docs/reports/radio-check-12.md`, at most 25 lines: each row pass or fail with its values, and the frames rigctl sent. Commit and push branch `radio-check-12`. Hand back at most 3 lines: the failures first.
