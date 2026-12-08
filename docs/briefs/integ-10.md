# integ-10: merge nor-flash, tuner-start and hw-unknowns, for test.8

Agent: pmr171-dev, Opus high (merges in bus, relay and TX-side code). Call budget 40, hard: 26 for the merges and their conflicts, 14 for the build and the report. Never guess (a hard rule since 8 Dec 2026): what you can't check, say is not known and what would settle it. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

Worktree `/home/user/Work/pmr171-wt/integ-10`, branch `integ-10` in both repositories (main 93f42278 = master, fork 27a443e0 = pmr171, which hold integ-9: tuner-switch, settings-g89, owner-asks, scope-out, js8-first). Merge, with merge commits (never squash or rebase), in this order:
- main: `origin/tuner-start` (67f5c981; it holds tuner-switch), `origin/nor-flash` (bdd16c06), `origin/hw-unknowns` (6aa49d51, docs only).
- fork: `origin/tuner-start` (4b2506b7), `origin/nor-flash` (508a07df). hw-unknowns has no fork change.

Conflicts: keep both sides' behaviour (scene lists and stubs unioned, both Makefile blocks and test lists, the diag row's fields from both). Read each branch's report (`docs/reports/<branch>.md`, by search) only where a conflict needs it. Say each conflict and how you resolved it. Fix code only where the merge itself breaks it, and say so.

Checks, yours: `tools/build-uhsdr.sh firmware-pmr171` on the merged pair (rc 0, warnings at most 36, layout ok, nor and pins checks ok, bank 1 free stated: the floor is 65,536 B; if under, stop and say so without cutting anything), and the host tests of any file a conflict touched plus test_expander, test_tuner, test_norflash and test_bk_glue (say the counts). The whole panelsim and `make check test` are run by the coordinator in the merge check: don't start them.

Other jobs run beside you: `store-v2` (don't merge it). No device, no `openocd`. Leave `STATUS.md`, `README.md`, `CHANGELOG.md` alone (a conflict there: take master's). Scratch under `$CLAUDE_JOB_DIR/tmp/i10-*`. Every run through `tools/capped.sh`. Push `integ-10` in both repositories, never master or pmr171. Report `docs/reports/integ-10.md`, at most 15 lines: the merges with their hashes, each conflict, the build result and bank 1 free. Hand back at most 4 lines. Written 8 Dec 2026 by the coordinator.
