# link-keys-2: the second link ENCODER turn of a session is dropped

Agent: pmr171-dev, Opus high (the link's key path in firmware). Call budget 45, hard: 10 for reading, 18 for the trace, code and host tests, 9 for the builds, 8 for checks and the report. Run times on this busy machine: a build 3-6 min; run each long one detached with a summary file and wait on it yourself in calls of at most 280 s. Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026): every claim with its source. Written 11 Dec 2026 by the coordinator.

## Why
radio-check-11 (`git show 558899e1:docs/reports/radio-check-11.md`, row 2 and Findings) on merge 24: in each of three link sessions the second ENCODER turn (always the KEY with seq 7) moved 0 steps and its KEY_DONE came after 147-153 ms instead of 9-30 ms; every other turn moved exactly its count. A KEY MODE press answered at 197 ms. Also: link-keys' report and that brief named `ts`+0x190 as the tune step; it is `ts.tune_step` (uint8), the step in Hz is `df.tuning_step` (`df`+8).

## Start
Worktree `/home/user/Work/pmr171-wt/link-keys-2`, branch `link-keys-2` in both repositories (based on merge 24). Read by search: `docs/reports/link-keys.md`, the link's KEY handling in `firmware/oproto/` and the fork's `pmr171_oproto_glue.c` (queueing, the KEY_DONE wait, a per-session or first-keys state), how a link ENCODER turn reaches the tune path (link-keys' change), what else runs on the first keys of a session (screen wake, key light, a panel's first-key swallow, a debounce or hold timer near 150 ms), and radio-check-11's scripts in `/home/user/.claude/jobs/8d7d82b5/tmp/rc11/` (the frames sent: what came before seq 7).

## What to do
1. Find why that turn is dropped (file:line), from the code and the frames radio-check-11 sent. Fix it so every turn moves its count, whatever comes before it in the session. A host test that sends the same frame sequence and fails with the fix taken out.
2. Correct the step field in `docs/reports/link-keys.md` (one line: `df.tuning_step`, `df`+8, in Hz).
3. The receive-only radio row that would confirm it.
TX range, TX lock and every protection hold as they are; no key reachable by the link may key the radio that can't today.

## Leave alone
`firmware/txcarrier/`, `firmware/txswitch/`, the calibration code, `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`, `vendor/`, `swd/`. No device, no flash write, no key-up. A file you change that this brief's checks don't name: search the build files and check scripts for its name and run the harnesses found. A new fork call the panel can reach gets a stub in `tools/panelsim/main/stubs.c`. Scratch under `$CLAUDE_JOB_DIR/tmp/lk2-*`.

## Checks and report
On your final code: `tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-rx`, one build per image (rc 0, warnings at most 36, guards ok, bank 1 free stated), the host tests you touched with their mutants (each under `tools/capped.sh`, as the Makefile runs them). The full `make check test` and panelsim are the coordinator's. Commit and push after each item, in both repositories where both change. Report `docs/reports/link-keys-2.md`, at most 15 lines. Hand back at most 3 lines.
