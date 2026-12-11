# encoder-first: the first link ENCODER turn after the link has been open 0.3 s is dropped

Agent: pmr171-dev, Opus high (the link's session set-up and the main loop). Call budget 45, hard: 14 for reading and tracing, 15 for the code and host tests, 9 for the builds, 7 for checks and the report. Run times on this busy machine: a build 3-6 min; run each long one detached with a summary file and wait on it yourself in calls of at most 280 s. Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026): every claim with its source. Written 11 Dec 2026 by the coordinator.

## Why
`docs/reports/link-keys-2.md` (read it whole, with its evidence paths): on the radio (merge 24), the first link ENCODER turn sent 0.3 s or more after the link opens moves 0 and its KEY_DONE takes 130-150 ms; one sent within 15 ms of the open moves, and every turn after the dropped one moves. Ruled out there: SWD reads (no halt), the STATE_SET, the spacing, the autosave; `ks` clear, key-line panel 0. A KEY_DONE waits only for its steps to be taken (`firmware/oproto/oproto.c:1396`-`:1405`), so for about 150 ms nothing took them.

## Start
Worktree `/home/user/Work/pmr171-wt/encoder-first`, branch `encoder-first` in both repositories (based on link-keys-2 and merge 24). Read by search: what the link's HELLO and control (the "USB control" Allow path, the link-owned state) set up or schedule in the first 0.3 s, anything that runs once on the first input after it (a screen change or full redraw, a banner, the key light or backlight wake, a dim or sleep state that swallows the first knob step as a wake, the encoder driver's first read after a reset of its count), and how a link turn reaches the tune path (link-keys' change). How a physical knob turn behaves in the same state (a wake that swallows a step is a different thing from a lost step: say which this is).

## What to do
1. The cause (file:line), with the reasoning; mark inferences. If it's a wake that swallows the first step by design, a link turn must not be swallowed (the app isn't waking the screen by hand): fix that; if it's a lost step, fix it. A host test that replays the session (HELLO, control, a 0.3 s gap, turns) and fails with the fix taken out.
2. The receive-only radio row that confirms it (`rc11.py r2b`-style, with the 0.3 s gap).
TX range, TX lock and every protection hold as they are; no key reachable by the link may key the radio that can't today.

## Leave alone
`firmware/txcarrier/`, `firmware/txswitch/`, the calibration code, `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`, `vendor/`, `swd/`. No device, no flash write, no key-up. A file you change that this brief's checks don't name: search the build files and check scripts for its name and run the harnesses found. A new fork call the panel can reach gets a stub in `tools/panelsim/main/stubs.c`. Scratch under `$CLAUDE_JOB_DIR/tmp/ef-*`.

## Checks and report
On your final code: `tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-rx`, one build per image (rc 0, warnings at most 36, guards ok, bank 1 free stated), the host tests you touched with their mutants (each under `tools/capped.sh`, as the Makefile runs them). The full `make check test` and panelsim are the coordinator's. Commit and push after each item, in both repositories where both change. Report `docs/reports/encoder-first.md`, at most 15 lines. Hand back at most 3 lines.
