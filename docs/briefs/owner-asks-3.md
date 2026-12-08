# owner-asks-3: the six panelsim scenes part 1 broke

Agent: pmr171-dev, Opus high. Call budget 25, hard: 3 for reading, 10 for the fixes, 12 for panelsim and the report. Panelsim takes 15-25 min here: run it detached with a summary file and wait in calls of at most 280 s (the waits count). Never hand back with a run going. Never guess (a hard rule since 8 Dec 2026).

Worktree `/home/user/Work/pmr171-wt/owner-asks`, branch `owner-asks` in both repositories (main 32c6c3e2, fork c1dd8284). Read "Part 2" of `docs/reports/owner-asks.md`.

1. The fuapps* scenes: setting 671 now sits above the firmware update row in Settings › System, so the scenes open the wrong row. Decide where 671 belongs for the user (the update row is the one people need; the model answer is rare) and fix the order or the scene, saying why.
2. pickwspr60: the note line covers WSPR's status line and one text is lost. Keep WSPR's status line clear while the note shows (another line, or the note after the status), with the scene's check passing.
3. Panelsim all scenes on your final code: rc 0 with the count. If a firmware file changed: `tools/build-uhsdr.sh firmware-pmr171` (rc 0, warnings at most 36, bank 1 free: it was 66,596 B, the floor is 65,536 B, so add nothing you don't need) and the host tests you touched.

No device, no `openocd`. Leave `STATUS.md`, `README.md`, `CHANGELOG.md`, `tools/swd/` alone. Scratch under `$CLAUDE_JOB_DIR/tmp/oa3-*`. Every run through `tools/capped.sh`. Commit and push after each step. Report: a section "Part 3" in `docs/reports/owner-asks.md`, at most 8 lines. Hand back at most 4 lines. Written 8 Dec 2026 by the coordinator.
