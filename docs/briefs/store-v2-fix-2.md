# store-v2-fix-2: the last failing flash-store case, then the checks

Agent: pmr171-dev, Opus high (the owner's settings, keys and channels). Call budget 35, hard: 4 for reading, 13 for the case, 18 for the checks and the report. Run times on this busy machine: a build 3-6 min, panelsim 15-25 min, `make -C firmware check test` 30-45 min; run long ones detached as one chain with a summary file and wait in calls of at most 280 s (the waits count). Never hand back with a run going: plan the budget so the chain ends inside it. Never guess (a hard rule since 8 Dec 2026): what you can't check, say is not known and what would settle it.

Worktree `/home/user/Work/pmr171-wt/store-v2`, branch `store-v2` in both repositories (main 6b743327, code aec3cd69, fork 6146e0f5). Read the "Fix job" section of `docs/reports/store-v2.md`.

1. `case_first_failure_kept` (`firmware/test/test_flash_store.c:1316`) fails with the erase count at 0 and at 1. Print `erases_all()` and `programs` there, find which term fails and why, and fix the test or the code, whichever is wrong; say which and why. Every other case still passes.
2. Then one chain on your final code: `tools/build-uhsdr.sh firmware-pmr171` (rc 0, warnings at most 36, layout ok, guard test, bank 1 free; ELF to `/home/user/Work/pmr171-open-source/build/flash/store-v2-<fork hash>.elf`), panelsim all scenes, `make -s -C firmware check test FLASH_SRC=/nonexistent`, `test_flash_store`: rc 0 with counts.

Flash writes only in sectors 12-13; 0, 14, 15, 10-11 and the serial EEPROM never. No device, no `openocd`. Leave `STATUS.md`, `README.md`, `CHANGELOG.md`, `tools/swd/` alone. Scratch under `$CLAUDE_JOB_DIR/tmp/svf2-*`. Every run through `tools/capped.sh`. Commit and push after each step. Report: two lines added to the "Fix job" section and its Next. Hand back at most 4 lines. Written 8 Dec 2026 by the coordinator.
