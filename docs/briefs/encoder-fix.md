# encoder-fix: a knob turn that closes the linked view tunes too

Agent: pmr171-dev, Opus high (the key path in the fork). Call budget 40, hard: 8 for reading, 16 for the code and host test, 9 for the builds, 7 for checks and the report. Run times on this busy machine: a build 3-6 min; run each long one detached with a summary file and wait on it yourself in calls of at most 280 s. Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026): every claim with its source. Written 11 Dec 2026 by the coordinator.

## Why
`docs/reports/encoder-first.md` (read it whole): the counters showed the first link ENCODER turn after the link opens taken by `Pmr171UiKeys_TakeTurn` while `Pmr171UiKeys_Covers()` is true (`pmr171_uikeys_glue.c:147`); inferred: the apps screen that comes up after the link opens (Poll's "linked view", `:929`-`:933`) gets the turn, `Pmr171UiApps_Key` closes it and passes the key to `apply`, which never tunes for the knob (`:818`-`:822`), and the steps are already off the dial. A physical knob turn takes the same path (`pmr171_keys_glue.c:320`).

## Start
Worktree `/home/user/Work/pmr171-wt/encoder-fix`, branch `encoder-fix` in both repositories (based on encoder-first, which adds the `pmr171_linkdiag` counters). Read by search: `Pmr171UiApps_Poll` and `Pmr171UiApps_Up` (what opens when the link opens, what the linked view shows), `Pmr171UiKeys_TakeTurn`, `Covers`, `apply`, and the host tests that already cover `firmware/uikeys/` or the apps screens.

## What to do
1. Confirm the inference from the code (what opens on the link, and why `apply` drops the knob). Then: a knob turn (link or physical) that closes the linked view gives its steps to the dial, as a turn with nothing covering would. Other screens that take the knob for their own use (lists, menus, the Audio panel) keep it as now. Say in the report what the linked view is for and whether it should open on a link at all (recommend; don't change that).
2. A host test of that decision (the linked view up, a turn: the dial moves by its count; a list up, a turn: the list moves, the dial doesn't), failing with the fix taken out. If the logic sits only in the fork's glue, move the decision into a small function in `firmware/uikeys/` the glue calls, so it can be tested.
TX range, TX lock and every protection hold as they are.

## Leave alone
`firmware/txcarrier/`, `firmware/txswitch/`, the calibration code, `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`, `vendor/`, `swd/`. No device, no flash write, no key-up. A file you change that this brief's checks don't name: search the build files and check scripts for its name and run the harnesses found. A new fork call the panel can reach gets a stub in `tools/panelsim/main/stubs.c`. Scratch under `$CLAUDE_JOB_DIR/tmp/ex-*`.

## Checks and report
On your final code: `tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-rx`, one build per image (rc 0, warnings at most 36, guards ok, bank 1 free stated), the host tests you touched with their mutants (each under `tools/capped.sh`, as the Makefile runs them). The full `make check test` and panelsim are the coordinator's. Commit and push after each item, in both repositories where both change. Report `docs/reports/encoder-fix.md`, at most 15 lines, with the receive-only radio row that confirms it. Hand back at most 3 lines.
