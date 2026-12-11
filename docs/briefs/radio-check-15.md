# radio-check-15: bank2-code's final image through a settings save, receive only

Agent: pmr171-dev, Sonnet (a scripted device run). Call budget 20, hard: 4 for reading, 3 for the script, 9 for device rows, 4 for the report. Never guess (a hard rule since 8 Dec 2026): each result with its evidence; what a row can't show is said to be not known. Written 11 Dec 2026 by the coordinator.

## Why
`docs/reports/bank2-code.md`: the compass module now runs from flash bank 2, and the store erases sectors in bank 2. Its radio rows left out the forced settings save with `diag` after it, and the end state reads. The final commit's full image (master 48530021, fork a57da37f) built rc 0, layout ok: `/home/user/Work/pmr171-open-source/build/flash/b2c-a57da37f.elf`.

## Start
Worktree `/home/user/Work/pmr171-wt/radio-check-15`, branch `radio-check-15` (main only). Read by search: `docs/device-runs.md` § Guards and § Audio muted; `docs/reports/radio-check-14.md` rows 1, 3 and 5 (repeat them; its scripts are in `/home/user/.claude/jobs/8d7d82b5/tmp/rc14/`: `rc14.py`, `rc5lib.py`, `mute.py`; copy what you use to `$CLAUDE_JOB_DIR/tmp/rc15/`); `docs/reports/bank2-code.md` (how it read that the compass ran from bank 2).

## Rows, in one script
1. **Install** the ELF above as radio-check-14 row 1: `pmr171_calib_imported` 1, `diag` no problems, `store-check` valid, speaker volume 0 at `ts`+8 (else `mute.py`).
2. **The compass from bank 2**: the read bank2-code used, once more.
3. **A save**: radio-check-14 row 3: `diag` twice 30 s apart with the scope and waterfall running; set setting 550 to 1 over the link, wait for the autosave count to move, `diag` again (waterfall lines still rising, panel DMA rising, fallbacks 0, timed out 0, no reset: say how a reset would show); set 550 back to 0 and wait for its save too.
4. **End state**: radio-check-14 row 5 (3.503 MHz LSB, VFO, Hop off, "USB control" Allow, 550 "never", `store-check` valid, `diag`, speaker volume 0).

Receive only: never press PTT, long 1-4, TUNE or hold `.`; no CAT 0x00, 0x07, 0x0C, 0x21, 0x50, 0x51 or 0x65; no key-up of any kind. No flash write but the install; no SWD write at all. No frequency or channel content in anything committed.

## Leave alone
Code, `uhsdr/`, `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`, `vendor/`, `swd/`. Scratch only under `$CLAUDE_JOB_DIR/tmp/rc15/`.

## Report
`docs/reports/radio-check-15.md`, at most 12 lines: each row pass or fail with its evidence. Commit and push branch `radio-check-15`. Hand back at most 3 lines: the failures first.
