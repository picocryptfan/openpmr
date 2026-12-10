# chan-capacity: the channel store's extension room (refused after 55 entries with 1000 channels in use)

Agent: pmr171-dev, Opus high (the user's channels: their data). Call budget 60, hard: 12 for reading, 30 for the code and host tests, 10 for the builds, 8 for checks and the report. Run times on this busy machine: a build 3-6 min; run each long one detached with a summary file and wait on it yourself in calls of at most 280 s. Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026): every claim with its source. Written 10 Dec 2026 by the coordinator.

## Why
`docs/reports/chan-steps-review.md` note 5: with all 1000 channels in use, a new extension entry (power step, level, DCS) is refused after 55 (`chanstore.h:31`, `:37`, `chanstore.c:261`, `:344`: 4001 + E + 41 > 4096 words), and a link CHAN_SET carrying one then answers NOT_STORED with its record already written (`memmap.c:296`-`:297`): the client is told it failed when half of it stuck. `docs/reports/queue-audit.md` (branch queue-audit) found it still open. The owner wants every stock feature and full control from a phone or laptop: a full channel list must keep each channel's settings.

## Start
Worktree `/home/user/Work/pmr171-wt/chan-capacity`, branch `chan-capacity` in both repositories. Read by search: `firmware/chanstore/` (the layout, the extension entries, the reserve, the save and its power-cut handling), `memmap.c` around `:296`, chan-steps-review's note 5, `docs/reports/chanimport-off.md` (the import fills the store), and the host tests that cover the store (search the build files for `chanstore`).

## What to do
1. **No half-stored answers**: a CHAN_SET (and the radio's own channel save) whose extension entry can't be stored either stores nothing and answers NOT_STORED, or stores the record and says plainly that the extension part wasn't kept: pick the one the client can act on, say why, in `docs/protocol.md` too. Host tests.
2. **More room, if it fits**: whether the extension entries can be packed smaller or the reserve shrunk so 1000 channels each keep their power step, level and DCS, inside sectors 12-13 and with the store's power-cut safety unchanged. If it fits without a layout change, do it; if it needs a new layout, design it with the move from the old one (the stores already on radios must open and move without loss) and build it only if it fits this budget, else write the design in the report. Never touch sectors 0, 14 or 15 or the serial EEPROM.
3. **Host tests**: 1000 channels each with an extension entry (stored, or the plain answer of item 1), power cuts mid-save, an old store opened by the new code.

## Leave alone
TX code, the calibration code, `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`, `vendor/`, `swd/`. No device, no flash write. A file you change that this brief's checks don't name: search the build files and check scripts for its name and run the harnesses found. A new fork call the panel can reach gets a stub in `tools/panelsim/main/stubs.c`. Scratch under `$CLAUDE_JOB_DIR/tmp/cc-*`.

## Checks and report
On your final code: `tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-rx`, one build per image (rc 0, warnings at most 36, guards ok, bank 1 free stated), the host tests you touched with their mutants (each under `tools/capped.sh`, as the Makefile runs them). The full `make check test` and panelsim are the coordinator's. Commit and push after each item, in both repositories where both change. Report `docs/reports/chan-capacity.md`, at most 30 lines. Hand back at most 4 lines.
