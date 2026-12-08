# js8-parity: every corpus line sent as JS8Call sends it

Agent: pmr171-dev, Opus high (code in the image). Call budget 50, hard: 8 for reading, 32 for the causes, the fixes and tests, 10 for the build and the report. Never guess (a hard rule since 8 Dec 2026): what you can't check, say is not known and what would settle it. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

Worktree `/home/user/Work/pmr171-wt/js8-hb`, branch `js8-hb` in both repositories (main be504b16, fork b2f18a90). Read `docs/reports/js8-hb.md` (all), then by search and ranges our `js8_build` and JS8Call's message building in `firmware/third_party/js8call`; your predecessor built JS8Call's own packing on the host with Qt 6: reuse that harness.

A station on JS8Call must get exactly what JS8Call would have sent for the same typed line. Today 20 corpus lines differ from JS8Call's frames, and lines 145-147's data frames after the heartbeat differ too.
1. For each differing line: the cause, traced to the code on both sides (group the lines by cause).
2. Fix each cause so our frames equal JS8Call's, including JS8Call's rule that drops my own call from the start of every line (ours drops it only before a heartbeat).
3. The CQ number (CQ DX and the others) carried to `js8_msg` and `oproto`, so the inbox and the phone show it.
4. Host tests: the whole 332-line corpus compared frame for frame with JS8Call's harness (0 differences, or each remaining one named with why), each fix shown failing before.

TX Lock's default and the TX range's default stay as they are; every protection holds. Other jobs run beside you: `settings-g7-10` (`firmware/settings/`, `ui_menu.c`), `store-v2`. Stay out of their files. No device, no `openocd`, no USB serial port, no key-up. Leave `STATUS.md`, `README.md`, `CHANGELOG.md` alone. Scratch under `$CLAUDE_JOB_DIR/tmp/jpar-*`. Every build and test run through `tools/capped.sh` (the last job forgot).

Checks, yours: `tools/build-uhsdr.sh firmware-pmr171` (rc 0, warnings at most 36, layout ok, bank 1 free stated, floor 65,536 B: bank 1 is 66,428 B free on the base, so if you'd go under, stop and say so; ELF to `/home/user/Work/pmr171-open-source/build/flash/js8-hb-<fork hash>.elf`, checked to exist), test_js8, test_js8run and the oproto/web tests you touch, with counts. The whole panelsim and `make check test` are run by the coordinator. Commit and push after each step. Report: a section "Parity" in `docs/reports/js8-hb.md`, at most 15 lines. Hand back at most 4 lines. Written 8 Dec 2026 by the coordinator.
