# cat-hop: stock CAT 0x49 (frequency hopping) on ours, and CAT 0x44's reply checked

Agent: pmr171-dev, Opus high (CAT code with host tests, both repositories). Call budget 60, hard: 12 for reading, 30 for the code and host tests, 10 for the builds, 8 for checks and the report. Run times on this busy machine: a build 3-6 min; run each long one detached with a summary file and wait on it yourself in calls of at most 280 s. Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026): every claim with its source. Written 10 Dec 2026 by the coordinator.

## Why
The owner wants every stock feature on ours and full control from a computer; frequency hopping is a stock feature kept and improved. `docs/reports/cat-unknown.md` (this branch: read it whole) found, from the V3.7.2 backup: 0x49 turns the stock's hopping on or off with a hop count (high), and 0x43 writes the same 26 bytes of a channel record (+0x4C-0x65, the DMR fields) that 0x44 reads, so `docs/reports/start-trace.md` § 5, the 0x44 lines of `docs/stock-firmware.md` and ours' `chan_summary_wire` may describe 0x44's reply wrongly (high from the offsets; not checked against 0x44's own case).

## Start
Worktree `/home/user/Work/pmr171-wt/cat-hop`, branch `cat-hop` in both repositories (based on cat-unknown). Read by search: cat-unknown's report and its 0x49 and 0x43 rows; `firmware/hop/` (ours' hopping: how it is turned on and off, its hop count and what it saves and restores); `firmware/cat/` and the fork's `pmr171_cat_glue.c` (how 0x42 was added: follow it); `chan_summary_wire` (`firmware/channel/channel_manager.c`) and its tests; start-trace § 5. The stock: `tools/stock-ana.sh` (the V3.7.2 backup); listings stay outside the repository.

## What to do
1. **0x44 checked**: read the stock's 0x44 case itself and say what its reply holds, byte by byte (high, medium or not known). If ours' `chan_summary_wire` differs, make it match the stock and fix start-trace § 5 and stock-firmware.md's 0x44 lines; if it already matches, say so and change nothing. Host tests on the reply's bytes.
2. **0x49 on ours**: d0 nonzero turns ours' hopping on and d0 zero turns it off, d1-d2 (big-endian) the hop count clamped as the stock does (1-1000), through ours' existing hop setters; d3 and d4 stored only if ours has a matching field, else ignored and said so. Echo as the stock does. Refused in TX if ours' hopping can't start or stop keyed, and say which. If ours' hopping has no hop count or works too differently to map, implement on and off only and write down why. Host tests: on, off, the clamps, refused cases; each fails with its line taken out.
3. Not 0x65 (the stock's factory setup: ours never writes the calibration), not 0x50 or 0x51 (they key TX), not 0x25 or 0x45 (meanings not known): leave them as cat-unknown left them.

## Leave alone
TX code, `firmware/txswitch/`, `firmware/txcarrier/`, the calibration code, `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`, `vendor/`, `swd/`. No device, no flash write, no key-up. A new fork call the panel can reach gets a stub in `tools/panelsim/main/stubs.c`. Scratch under `$CLAUDE_JOB_DIR/tmp/chop-*`.

## Checks and report
On your final code: `tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-rx`, one build per image (rc 0, warnings at most 36, guards ok, bank 1 free stated), and the host tests you touched (`test_cat`, the hop and channel tests). The full `make check test` and panelsim are the coordinator's, in the merge check. Commit and push after each item, in both repositories where both change. Report `docs/reports/cat-hop.md`, at most 30 lines: 0x44's reply and what changed, 0x49 and its mapping, tests with the mutants, checks with counts. Hand back at most 4 lines.
