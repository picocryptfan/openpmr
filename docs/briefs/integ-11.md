# integ-11: merge js8-hb, menu-out (with settings-g7-10) and legacy-temp

Agent: pmr171-dev, Opus high (merges in settings, key, meter and TX-protection code). Call budget 45, hard: 30 for the merges and their conflicts, 15 for the build and the report. Never guess (a hard rule since 8 Dec 2026): what you can't check, say is not known and what would settle it. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

Worktree `/home/user/Work/pmr171-wt/integ-11`, branch `integ-11` in both repositories (main = master, fork 811c603f = pmr171: test.8). Merge, with merge commits (never squash or rebase), in this order:
- main: `origin/js8-hb` (04c96ab4 plus the coordinator's pin fda42d5e: take the branch head), `origin/menu-out` (88c207c3 or its head; it holds settings-g7-10), `origin/legacy-temp` (ccb1aff2 or its head; it branched from an older menu-out).
- fork: the same three branches' heads.

Conflicts: keep both sides' behaviour (scene lists and stubs unioned, both Makefile blocks and test lists, settings rows from both, the rows check's lists from both). One known meeting point: menu-out-fix-5 gave the TCXO a row because the image read it, and legacy-temp takes UHSDR's TCXO code out; after the merge, if nothing reads the TCXO field, move it to NOT_READ with that reason; if something still does, keep the row. Say each conflict and how you resolved it. Fix code only where the merge itself breaks it, and say so.

Checks, yours: `tools/build-uhsdr.sh firmware-pmr171` on the merged pair (rc 0, warnings at most 36 from the build log's own count, layout ok, legacy guard ok, bank 1 free stated), the rows check, `test_settings`, `test_menuwalk`, `test_uiapps`, `test_js8`, the meters, txprotect and lights tests. The whole panelsim and `make check test` are run by the coordinator in the merge check: don't start them. A review of menu-out runs beside you: if it lands fixes on menu-out before you finish, merge its new head too.

No device, no `openocd`. Leave `STATUS.md`, `README.md`, `CHANGELOG.md` alone (a conflict there: take master's). Scratch under `$CLAUDE_JOB_DIR/tmp/i11-*`. Every run through `tools/capped.sh`. Push `integ-11` in both repositories, never master or pmr171. Report `docs/reports/integ-11.md`, at most 15 lines: the merges with their hashes, each conflict, the build result and bank 1 free. Hand back at most 4 lines. Written 8 Dec 2026 by the coordinator.
