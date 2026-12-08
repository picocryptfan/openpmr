# js8-hb: lines starting CQ or HB go out as JS8Call's heartbeat frames

Agent: pmr171-dev, Opus high (code in the image). Call budget 45, hard: 8 for reading, 27 for the code and tests, 10 for the build and the report. Never guess (a hard rule since 8 Dec 2026): what you can't check, say is not known and what would settle it. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

Worktree `/home/user/Work/pmr171-wt/js8-hb`, branch `js8-hb` in both repositories (main 560f1bde, fork 811c603f). Read `docs/reports/js8-first.md` (line 13: JS8Call sends lines starting "CQ" or "HB" as heartbeat frames, `packHeartbeatMessage`, checked before the directed one; `js8_build` sends them as free text), then by search and ranges JS8Call's `packHeartbeatMessage`, its callers and the frame-type order in `firmware/third_party/js8call`, and our `js8_build` in `firmware/js8/`.

1. Port JS8Call's heartbeat packing into `js8_build`, in JS8Call's order (heartbeat checked before directed), with the same frame bits, the grid handling and the CQ variants JS8Call accepts. A line JS8Call would not pack as a heartbeat stays as it is today.
2. The receive side: our decoder shows a heartbeat frame as JS8Call shows it (say what it showed before).
3. Host tests: for each CQ and HB form JS8Call packs, our frame bits equal JS8Call's (from its source's own packing, run on the host if it builds, or tables derived from it: say which); the js8-first corpus of 332 lines run again, with the count of lines that change frame type; each new test shown failing on today's code.

TX Lock's default and the TX range's default stay as they are; every protection holds. Other jobs run beside you: `settings-g7-10` (`firmware/settings/`, `ui_menu.c`), `store-v2`. Stay out of their files. No device, no `openocd`, no USB serial port, no key-up. Leave `STATUS.md`, `README.md`, `CHANGELOG.md` alone. Scratch under `$CLAUDE_JOB_DIR/tmp/jhb-*`. Every run through `tools/capped.sh`.

Checks, yours: `tools/build-uhsdr.sh firmware-pmr171` (rc 0, warnings at most 36, layout ok, bank 1 free stated, floor 65,536 B; ELF to `/home/user/Work/pmr171-open-source/build/flash/js8-hb-<fork hash>.elf`, checked to exist), test_js8 and test_js8run with counts. The whole panelsim and `make check test` are run by the coordinator after you hand back. Commit and push after each step. Report `docs/reports/js8-hb.md`, at most 15 lines. Hand back at most 4 lines. Written 8 Dec 2026 by the coordinator.
