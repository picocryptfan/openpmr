# store-v2-review: the combined store's flash writes, migration and power-cut cases (flash-design job 2)

Agent: pmr171-dev, Opus xhigh (the owner's settings, keys and channels). Call budget 55, hard: 3 to start the checks, 40 for the review, 12 for the checks' result and the report. Review only: no code changes; the fixes go to a fix job. Never guess: what you can't check, say is not known and what would settle it.

Worktree `/home/user/Work/pmr171-wt/store-v2`, branch `store-v2` in both repositories (main 14ab2d29, test e959f2d4; fork 4d2c8636). First, start `make -s -C firmware check test FLASH_SRC=/nonexistent` on it, detached, through `tools/capped.sh 8G timeout 3600`, with its rc and failure count to a summary file under `$CLAUDE_JOB_DIR/tmp/svr-*` (it takes 30-45 min on this busy machine); wait in calls of at most 280 s only after your review is written, and never hand back with it running.

Read `docs/flash-design.md` §3, §4 and §6, `docs/reports/store-v2.md` (both sections), then the code by grep and ranges: `firmware/chanstore/chs2.[ch]`, the wrappers in `uhsdr_flash.c`, the glue's `Pmr171Store_*` and `Pmr171Chan_Init`, the guard, `firmware/test/test_chs2.c` and `test_flash_store.c`. ST's reference manual is at `~/Work/pmr171-docs/rm0433.pdf` (read sections with `pdftotext -f N -l M`, never the whole file): check the flash facts the code and the test model rely on (flash word size, programming a word twice, an all-ones program and its ECC, what a torn program or erase leaves, erase time, endurance).

Review hardest:
1. Every flash write: only sectors 12-13; 0, 14, 15 and the serial EEPROM never, on every path, including the migration and a failed one.
2. The migration's page picker (`pmr171_v1_page`) against every state Flash_InitA handled; a cut at any step leaves the old stores or the new one whole.
3. `prog()` leaving all-ones words erased, and the test model's matching change: right for the H743's flash, by RM0433?
4. The stock-import retry: a failed import at boot then a working save writes a store without the stock channels. How likely, what it loses, the fix.
5. Downgrade: the v1 sector is erased at the migration's boot, so a v1 build then shows no channels. Could the erase wait until the first copy needs that sector, and what would that cost?
6. `Pmr171Chan_Init` now runs from `Flash_Init`: the boot-fault counter and `ts` read earlier; a store closed by three boot faults means defaults and refused saves.
7. Settings saved one pair per word: copies per autosave and flash wear over years, by RM0433's endurance figure.

Report `docs/reports/store-v2-review.md`, at most 40 lines: findings ranked by harm, each with file:line, the failure in concrete steps, and the fix; the make check result; a verdict (merge as is, fix first, or redesign). Leave `STATUS.md`, `README.md`, `CHANGELOG.md` alone. No device, no `openocd`. Commit and push the report. Hand back at most 4 lines. Written 8 Dec 2026 by the coordinator.
