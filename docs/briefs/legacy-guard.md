# legacy-guard: the guard against old UHSDR code, and the first deletions

Agent: pmr171-dev, Opus high. Call budget 45, hard: 6 for reading, 22 for the guard and the deletions, 17 for the checks and the report. Written 7 Dec 2026 15:42 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

The owner, 7 Dec 2026: "we really need to purge or rewrite every piece of the old firmware so it doesnt keep coming up and giving us problems". The plan is `docs/legacy-purge-plan.md`: read § 2 (the guard) and § 3 job 1, and the map rows they name (M1, K4, H1, H2, D5) in § 1, by grep. This is job 1.

Worktree `/home/user/Work/pmr171-wt/legacy-guard`, branch `legacy-guard` in both repositories (main feec6d8e, fork 04e75e15).

1. The guard first: `tools/check-legacy-symbols.sh` and `tools/legacy-symbols.txt`, run by `tools/build-uhsdr.sh` beside the layout check, failing the build when a listed symbol is linked into the PMR-171 image. Its negative test: show it fails on today's image (before the deletions) and passes after.
2. Delete M1, K4, H1, H2 and D5 from the PMR-171 build. Where code is shared with other UHSDR boards, remove it under `PMR171_BOARD` or from the PMR-171 link, not from the other boards. Each deleted symbol goes into the list.
3. Others are working beside you: `tx-enable` changes `ui_driver.c` (`UiDriver_ShowTxErrorMessages`), `pmr171_uikeys_glue.c`, the eepromcal, expander, rfpath and txpolicy glue; `app-about` changes `firmware/uiapps/` and `pmr171_uiapps_glue.c`. Stay out of those files except to delete whole dead functions in `ui_driver.c` away from theirs, and keep each deletion its own commit so a merge conflict is easy to settle.

Checks: `tools/build-uhsdr.sh firmware-pmr171` (it waits on the build lock: others build too) with no new warnings, flash guard, layout and the new check passing, bank 1 free before and after; `tools/panelsim/check.py` all scenes (over 5 min: a timeout above that); `make -C firmware check test` in full (over 15 min). The ELF copied to `build/flash/legacy-guard-<fork hash>.elf`, and checked to exist.

No `openocd`, no radio, no USB serial port: the coordinator flashes and reads. Leave `STATUS.md`, `README.md`, `CHANGELOG.md`, `tools/swd/` alone. Scratch under `$CLAUDE_JOB_DIR/tmp/lg-*`. Every test and runner goes through `tools/capped.sh`; stop every run you start. Commit and push after each step.

Report `docs/reports/legacy-guard.md`, at most 20 lines: the guard and its negative test, each part deleted with its size, the checks with counts, bank 1 before and after, the ELF path, what to check on the radio, Next. Hand back at most 4 lines.
