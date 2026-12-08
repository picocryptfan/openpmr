# tuner-switch-4: the tunfail scene, then the full checks

Agent: pmr171-dev, Opus high. Call budget 25, hard: 3 for reading, 8 for the scene, 14 for the checks and the report. Run the build and panelsim as one detached chain with a summary file (panelsim takes 15-25 min here) and wait in calls of at most 280 s (the waits count). Never hand back with a run going. Never guess (a hard rule since 8 Dec 2026).

Worktree `/home/user/Work/pmr171-wt/tuner-switch`, branch `tuner-switch` in both repositories (main 38979c62, fork c5967214). Read "Part 3" of `docs/reports/tuner-switch.md`.

1. tunfail: in the sim the TX policy refuses the tune (TXP_REFUSED_FILTER_UNKNOWN: `Pmr171RfPath_Selection` finds no filter), so no tune starts. In this build the tune is held off anyway, so a failed state can only come from a real tune later. Set the failed state for the scene through a panelsim-only hook (as `Pmr171Tuner_SimState` is), and check the grey T. Then find, from the code, why the sim has no filter at 14.2 MHz, and say whether any other scene's TX checks are affected; fix it only if it is the sim's set-up and small.
2. One chain on your final code: `tools/build-uhsdr.sh firmware-pmr171` (rc 0, warnings at most 36, layout ok, bank 1 free; ELF to `/home/user/Work/pmr171-open-source/build/flash/tuner-switch-<fork hash>.elf`), panelsim all scenes (expect every scene to pass), and `make -s -C firmware build/test_tuner build/test_mainview` with each run: rc 0 with counts.

No device, no `openocd`. Leave `STATUS.md`, `README.md`, `CHANGELOG.md`, `tools/swd/` alone. Scratch under `$CLAUDE_JOB_DIR/tmp/ts4-*`. Every run through `tools/capped.sh`. Commit and push after each step. Report: a section "Part 4" in `docs/reports/tuner-switch.md`, at most 8 lines. Hand back at most 4 lines. Written 8 Dec 2026 by the coordinator.
