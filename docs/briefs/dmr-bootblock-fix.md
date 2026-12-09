# dmr-bootblock-fix: a failed page move never loses settings or brings a cleared key back

Agent: pmr171-dev, Opus high (the flash store holding the owner's settings and keys). Call budget 80, hard: 12 for reading, 40 for the fix and its tests, 28 for the checks and the report. Run times on this busy machine: a build 3-6 min (builds queue on a lock), panelsim 15-25 min, `make -C firmware check test` 30-45 min. Run each long one detached with a summary file and wait on it yourself in calls of at most 280 s (`timeout 280 tail --pid=PID -f /dev/null`); never end a turn or hand back with a run going. Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026). Written 9 Dec 2026 by the coordinator.

## Why
The review `docs/reports/dmr-bootblock-review.md` (branch `dmr-bootblock`, read it whole): when a store must move to the other page and a flash step fails during the move (an error, not a power cut), the next start can lose settings saved after it and bring a cleared key back (fork `uhsdr_flash.c:1071`, `:1389`, `:1103`-`:1120`); key stores have the same flaw with a one-slot window (`:1327`), which master has too. Its harness: `$CLAUDE_JOB_DIR/tmp/bootblock-review/blobcut.c` (outside the repository; read it, don't run it from there).

## What to do (worktree `/home/user/Work/pmr171-wt/dmr-bootblock`, branch `dmr-bootblock`, both repositories)
1. **Fix** every move path (blob, key, settings) so a failed flash step during a move leaves the store as it was before the call: the half-filled page erased (or never made valid) and the old page still the one read at start, and the caller told the write failed. Power cuts must stay as safe as the review found them.
2. **Tests** in the repository's flash store tests (`test_flash_store` or beside it): the harness's cases, injected flash errors at every step of a move with records, keys and settings present, and power cuts with records present (the review found none). Each shown failing on the code before the fix (say how many).
3. **Should-fix items** from the review: the link messages 0xC0-0xC3 get the protocol's minor bump or a capability bit, as `docs/protocol.md`'s rules say, with the doc's rows settled (`:132`, `:183`); the status flags right during the first transfer after a start (`dmrboot.c:107`), with a test.

Sectors 0, 14 and 15 and the serial EEPROM: never erased or written. No device, no key-up.

## Leave alone
As in `docs/briefs/dmr-bootblock.md`.

## Checks
As in `docs/briefs/dmr-bootblock.md` § Checks, on the final code (ELF `dmr-bootblock-<fork hash>.elf`). Report: a § Fix in `docs/reports/dmr-bootblock.md`, at most 15 lines: what changed with file:line, tests and how many failed before, checks with counts, the ELF. Hand back at most 4 lines.
