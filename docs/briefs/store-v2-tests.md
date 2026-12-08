# store-v2-tests: test_flash_store on the combined store, and store-v2's checks

Agent: pmr171-dev, Opus high (the owner's settings and channels: user data). Call budget 50, hard: 8 for reading, 22 for the tests, 20 for the checks and the report. Run times: the firmware build about 3 min; `make -C firmware check test` about 20 min; `tools/panelsim/check.py` 10-20 min. Start them as one detached chain with a summary file right after your last code commit (copy `/home/user/.claude/jobs/8d7d82b5/tmp/sv-chain/chain.sh` to `$CLAUDE_JOB_DIR/tmp/sv-chain2/` and run it there), and wait in calls of at most 280 s: those waits are in your checks budget. Never hand back with a run going. Written 8 Dec 2026 02:02 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

Worktree `/home/user/Work/pmr171-wt/store-v2`, branch `store-v2` in both repositories (main 6c3b0aa0, fork 81f45619). Read `docs/reports/store-v2.md` (15 lines) first, then `firmware/test/test_flash_store.c` and the code it drives by grep and ranges.

store-v2 moved settings and keys from the page in sectors 10-11 into CHS2 in 12-13 and removed the page writer. `test_flash_store` now fails 28 of 35 cases, all on the removed writer. Rewrite them so every risk they covered is still covered on the new path:
- v1 page reader: the page `pmr171_v1_page` picks for each state Flash_InitA handled (transfers, a power cut in a transfer, stock leftovers, a blank page), built as raw sector images, then migrated: every setting and key comes over, 10-11 never written.
- read-back and watchdog cases: moved to saves in 12-13.
- guard: 10-11 refused, 12-13 allowed, 0, 14 and 15 refused.
A case whose code is gone is replaced by the case covering the same risk; none dropped without that. Say in the report, per old case, what covers it now. Fix code only for a real bug the tests find, and say so.

Then the checks: the chain (build, ELF to `/home/user/Work/pmr171-open-source/build/flash/store-v2-<fork hash>.elf`, panelsim, `make -C firmware check test FLASH_SRC=/nonexistent`, test_flash_store), all passing. No new warnings (base 36), bank 1 free said.

Other jobs run beside you: `decoders-mode`, `app-aprs`, `scope-draw`. Stay out of their files. No `openocd`, no radio, no USB serial port. Leave `STATUS.md`, `README.md`, `CHANGELOG.md`, `tools/swd/` alone. Every run through `tools/capped.sh`. Commit and push after each step. Report: add a section "Tests job" to `docs/reports/store-v2.md`, at most 15 lines, and update its Next. Hand back at most 4 lines.
