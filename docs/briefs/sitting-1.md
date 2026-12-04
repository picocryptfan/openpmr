# sitting-1: the plan for the owner's sitting with the tester build, one call per step

Agent: pmr171-dev, Sonnet (a test record from existing rows; no code). Call budget 20, hard: 8 for reading, 8 for writing, 4 for the check and the report. Written 4 Dec 2026 05:20 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/sitting-1`, branch `sitting-1` (main 1f0f5a1e). The sitting is about 15:00 UTC 4 Dec, the owner at the radio. The build: `~/Work/rc/1.0-beta1-test.1/firmware`'s `FW-NEW.bin` (inside the zip; also `~/Work/rc/1.0-beta1-test.1/FW-NEW.bin`, SHA-256 d8a8b455...). Read by grepping headings and reading only those ranges: `docs/device-runs.md` (Guards, Rows, ROM updater row, Order for the first session, and how one plan section is laid out), `docs/tester-guide.md` (stick, cable, Going back, TX Lock), and `python3 -I tools/swd/run.py --help | head -40`.

## What to do

Add a section "Plan: the tester build sitting (sitting-1)" to `docs/device-runs.md`, at most 60 lines, the same layout as the other plans: a table, one row per step, each with the radio's state set by hand, the one command the coordinator runs (an existing `tools/swd/run.py` row, or "none, the owner reports"), what it settles, and about how long. Point to the tester guide's steps rather than copy them. The steps, in this order:

1. Before anything: `probe`, then `verify-protected` (sectors 0, 14, 15 match the backup) on the radio as it is now.
2. Stock V3.7.6 by stick (the owner's OK first). Note which key starts the update: BAND or Power (the guide says BAND first; this settles it). Then `verify-protected`.
3. The tester build by stick (the owner's OK first). The owner notes: the boot screen and version, TX Lock on at first start, the stock channels copied. Then `verify-protected`.
4. Three looks on the tester build, the owner reports: the Apps grid opened from the WSPR screen (hold MENU): is the line through the GPS and HFSS tiles still there, and is the FT8 help line cut off (a photo of each); the S-meter's reading with a dummy load on the antenna socket and the band quiet (it read S9+40 on an empty band before); picking USB from the MODE list over WSPR leaves WSPR.
5. The cable update from the app, then the cable revert to the stock build (the owner's OK for each write, dummy load on; the tester guide's steps). `verify-protected` after each.
6. Back to the tester build by stick or cable, then one key-up (the owner there and their OK in the moment): TX Lock off, lowest power, a dummy load or the owner's antenna through the ATU, as the owner picks; the owner watches the power and SWR, and keys for at most 5 s. The power read, the SWR, and that the SWR trip holds if it shows.
7. A stop list: any `verify-protected` failure, an error code on the screen, a power cut during a write, or SWR above the trip: stop, and what comes next for each (from the tester guide's Going back).

Mark every write and the key-up as needing the owner's OK in the moment. Use no values read from this unit (calibration, channels, ids, keys).

## Leave alone

No device, no `openocd`, no USB serial port, no key-up: this job only writes the plan. Code, `web/`, `tools/swd/`, `STATUS.md`, `docs/status-archive.md`, `docs/tester-guide.md`. Scratch under `$CLAUDE_JOB_DIR/tmp/s1-*`, never `/tmp`.

## Checks

Every row named in the plan exists in `tools/swd/run.py` (grep each one and quote the count). The section is at most 60 lines.

## Report

Add a section "sitting-1" to `docs/reports/sitting.md`, at most 6 lines: the plan's place, the rows it uses, anything a step needs that no row does, Next. Commit the plan and the report separately and push the branch. Hand back at most 4 lines.
