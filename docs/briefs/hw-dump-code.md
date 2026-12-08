# hw-dump-code: the read-only dump script, its tests, the tester's guide

Agent: pmr171-dev, Opus high (code for other people's radios and their data). Call budget 70, hard: 8 for reading, 45 for the code and tests, 17 for the checks and the report. No device, no `openocd` on the radio: tests run against the stand-in only. Never guess (a hard rule since 8 Dec 2026): what you can't check, say is not known and what would settle it. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

Worktree `/home/user/Work/pmr171-wt/hw-dump`, branch `hw-dump` (main ac51b601). Build exactly what `docs/hw-dump-design.md` sets out (read it whole: it is 114 lines and is the spec), with its section 6 as the file list and section 5 as the test list. Reuse `tools/swd/run.py`'s guards and `tools/swd/standin_openocd.py` where they fit; don't change `tools/swd/` behaviour (add to the stand-in only).

The owner hasn't answered the design report's four questions yet; build with its recommendations: 1, the receive checklist and the RDP level 1 warning; 2, the guide says P6 pins 1 and 2 are 3V3 and NRST in either order, with how to tell them apart safely; 3, private dumps go nowhere until we ask for one; 4, `CONTRIBUTING-HARDWARE.md` and `.github/ISSUE_TEMPLATE/hardware-dump.md` on this branch only (they go live only when merged to master, which waits for the owner's yes).

The build table's first entry: our unit's stock app hash, computed from `~/Work/pmr171-re/swd/dump-*/flash_2M.bin` (read only, the hash alone goes in the repository; no bytes, no calibration, nothing else from that folder). Nothing under `vendor/` or `swd/` committed.

Plain words and Canadian spelling in the guide and every message the script prints; read `~/claude-guides/claude-style-guide/STYLE.md`'s sections on plain writing first. No legal commentary.

Checks: `tools/capped.sh 2G ~/Work/.venv/bin/python -I -m pytest -q -p no:cacheprovider tools/hw-dump/ tools/swd/test_run.py` (counts only), and a run of the script against the stand-in printing its summary. Leave `STATUS.md`, `README.md`, `CHANGELOG.md` alone. Scratch under `$CLAUDE_JOB_DIR/tmp/hwc-*`. Commit and push after each step. Report `docs/reports/hw-dump-code.md`, at most 25 lines: files and sizes, each section 5 test and whether it failed before its code, the stand-in run's summary, what's not known, Next (an xhigh review, then one read-only device run). Hand back at most 4 lines. Written 8 Dec 2026 by the coordinator.
