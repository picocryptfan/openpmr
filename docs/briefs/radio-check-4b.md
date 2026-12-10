# radio-check-4b: radio-check-4's rows 3-5, and why each failed

Agent: pmr171-dev, Opus high (device rows and judging what fails). Call budget 45, hard: 6 for reading, 27 for device rows, 6 for reading code behind a failure, 6 for the report. Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026): each result with its evidence; what a row can't show is said to be not known. Written 10 Dec 2026 by the coordinator.

## Why
radio-check-4 (`docs/reports/radio-check-4.md`, this branch: read it whole) stopped at its budget: CAT 0x42 showed no change with the channel list up the whole time, 0x49 on left Hop reading 0, CHAN_READ of 100 channels gave 12 CHAN frames and no CHAN_END, and the import and row 5 never ran. Its § Next has the exact steps. Its scripts and the scratch ELF with symbols are in `/home/user/.claude/jobs/8d7d82b5/tmp/rc4/`: reuse them.

## Start
Same worktree and branch: `/home/user/Work/pmr171-wt/radio-check-4`, `radio-check-4` (main only). The radio runs `build/flash/merge13-dd728482.elf` (main checkout); don't reinstall. Read by search: `docs/device-runs.md` § Guards; `docs/reports/cat-unknown.md` (0x42's refusals), `cat-hop.md` (0x49's mapping and refusals), `chanimport-off.md`; `docs/protocol.md` CHAN_READ, CHAN, CHAN_END and HOP_STATE.

## Rows, in order
1. **The list**: radio-check-4 § Next item 1 (read the chanui state; MENU if the list is up; read again). Then find out, from the key rows' script and the chanui code, what opened it.
2. **0x42 and 0x49** with the list closed: § Next item 2. If 0x49 still leaves Hop off, read cat-hop's code path for why (a refusal, a precondition such as a mode or a channel, or the wrong state read) and say which.
3. **CHAN_READ**: § Next item 3's first part (steps of 10, where it stops). If frames are lost, say where from the code (the link's send queue, its cap, the reply loop), file:line; no fix in this job.
4. **Import channels and the counts**: § Next item 3's rest, counts only (channels with a receive frequency in 0.1-1000 MHz, a mode the radio has, a printable name), ours after the import against sector 14 read by SWD (read only, deleted at the end).
5. **Receive on 40 m USB and 2 m FM** and the end state: 3.503 MHz LSB, Hop off, VFO mode, split, RIT and XIT off, "USB control" Allow, the store valid (read it), `diag`.

Receive only: never press PTT, long 1-4, TUNE or hold `.`; no CAT 0x00, 0x07, 0x0C, 0x21, 0x50, 0x51 or 0x65; no key-up of any kind. No flash write. No channel content, frequency or name in anything committed: counts only.

## Leave alone
Code, `uhsdr/`, `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`, `vendor/`, `swd/`. Scratch only under `$CLAUDE_JOB_DIR/tmp/rc4/`.

## Report
Add `## radio-check-4b` to `docs/reports/radio-check-4.md`, at most 30 lines: each row pass or fail with its evidence, each failure's likely cause (file:line) and the fix it needs. Commit and push branch `radio-check-4`. Hand back at most 4 lines: the failures first.
