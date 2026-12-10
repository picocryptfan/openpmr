# chanimport-off: are channels imported from the stock read 0x24 bytes off?

Agent: pmr171-dev, Opus high (the user's channels: their data). Call budget 50, hard: 12 for reading, 25 for the fix and host tests (if one is needed), 6 for the builds, 7 for checks and the report. Run times on this busy machine: a build 3-6 min; run each long one detached with a summary file and wait on it yourself in calls of at most 280 s. Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026): every claim with its source. Written 10 Dec 2026 by the coordinator.

## Why
`docs/reports/cat-hop.md` (this branch) noted, not checked: `chanimport_src` (`firmware/chanstore/chanimport.c`) copies a stock channel record from its start (block +0x24 + 0x74 n) into `chan_record_t`, whose field offsets count from the block (rx_hz at 0x3C = record +0x18). If nothing shifts by 0x24 between them, every channel a user brings over from the stock firmware would come in with wrong frequencies, modes and names.

## Start
Worktree `/home/user/Work/pmr171-wt/chanimport-off`, branch `chanimport-off` in both repositories (based on cat-hop). Read by search: `firmware/chanstore/chanimport.c` and `.h`, `chan_record_t` and its offsets (`firmware/channel/`), `firmware/test/test_chanstore.c` (how the import is tested and what its fixture's layout assumes), the fork's `pmr171_chan_glue.c` (where the import's source is read), `docs/stock-firmware.md` (the channel record's layout, by search for 0x74) and `docs/reports/cat-hop.md`. The stock's own record reads, if a fact is missing: `tools/stock-ana.sh` (the V3.7.2 backup); listings stay outside the repository.

## What to do
1. **Settle it** from the code and the stock's layout: where an imported record's bytes land in `chan_record_t`, field by field, and whether the host test's fixture is built with the same wrong assumption (a test that passes on a shifted layout proves nothing). Say right or wrong, with sources.
2. **If wrong**: fix the import so each field lands where the stock keeps it, with a host test built from the stock's layout as documented (not from `chan_record_t`), which fails on the old code. Check what else reads stock records through the same assumption (the CAT 0x44 reply, chansets, any export) and fix the same way, or list them if out of budget. No change to the store's own on-flash layout or to channels already stored in ours' format; if stored channels from an earlier import would now read differently, say so and how a user would get them right (a re-import from the stock's sectors, if they're still there).
3. **If right**: say so with the evidence, and correct cat-hop's note in its report.

## Leave alone
TX code, `firmware/txswitch/`, `firmware/txcarrier/`, the calibration code, `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`, `vendor/`, `swd/`. No device, no flash write. Never write flash sectors 0, 14 or 15 or the serial EEPROM from any code path. A new fork call the panel can reach gets a stub in `tools/panelsim/main/stubs.c`. Scratch under `$CLAUDE_JOB_DIR/tmp/cio-*`.

## Checks and report
If code changed, on your final code: `tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-rx`, one build per image (rc 0, warnings at most 36, guards ok, bank 1 free stated), and `test_chanstore` with any other host test you touched, with the mutants named. The full `make check test` and panelsim are the coordinator's. Commit and push after each item, in both repositories where both change. Report `docs/reports/chanimport-off.md`, at most 25 lines: right or wrong with the evidence, what changed, tests, checks with counts. Hand back at most 4 lines.
