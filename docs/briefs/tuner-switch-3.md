# tuner-switch-3: the last two T scenes

Agent: pmr171-dev, Opus high. Call budget 25, hard: 3 for reading, 10 for the scenes, 12 for panelsim and the report. Panelsim takes 15-25 min on this machine: run it detached with a summary file and wait in calls of at most 280 s (the waits count). Never hand back with a run going. Never guess (a hard rule since 8 Dec 2026).

Worktree `/home/user/Work/pmr171-wt/tuner-switch`, branch `tuner-switch` (main 7e7ebe99, fork 1dbfa733). Read the "Part 2" section of `docs/reports/tuner-switch.md`.

1. tunon: the white T is drawn but the scene finds 6 grey pixels in its box. Find whether they are the letter's soft edges matching a grey (then the check, not the drawing, is wrong: tighten it to the colours the T can have) or a real grey (then the state is wrong). Say which, with the pixel values.
2. tunfail: no T box or the wrong state. Print the tune's start result and the icon state into the scene's output, find which, fix the scene or the code.
3. Panelsim all scenes on your final code: rc 0 with the count. If a firmware file changed, also `tools/build-uhsdr.sh firmware-pmr171` (rc 0, warnings at most 36, bank 1 free) and the host tests you touched.

No device, no `openocd`. Leave `STATUS.md`, `README.md`, `CHANGELOG.md`, `tools/swd/` alone. Scratch under `$CLAUDE_JOB_DIR/tmp/ts3-*`. Every run through `tools/capped.sh`. Commit and push after each step. Report: a section "Part 3" in `docs/reports/tuner-switch.md`, at most 8 lines. Hand back at most 4 lines. Written 8 Dec 2026 by the coordinator.
