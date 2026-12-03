# sat-2: TLE sets fetched by the app, the next passes on the radio

Agent: pmr171-dev, Opus high (the app and the radio's UI). Call budget 36, hard: about 5 for reading, 12 for item 1, 13 for item 2, 2 for item 3, the last 4 for the report. Items in this order; stop an item that grows past its share plus 3 and put it in Next. Written 3 Dec 2026 08:55 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/sat-2`, branch `sat-2` in main (from master, 44256f6) and the fork (`uhsdr/`, from `pmr171`, 8a2cbc46). Read `docs/reports/sat-track.md` (short; its Next names this job). Search, don't read whole files: `web/sat.js` and `web/sat-ui.js` (TLE text to SAT_SET, the radio's list); the pass finder in `firmware/sat/sat_look.c` and how the fork's `pmr171_sat_glue.c` holds the sets and the observer (GPS or the stored position); the SAT TRACK menu item in the fork's `ui_menu.c` and how another PMR-171 menu shows a list (the channel list or the decoder list).

## What to do

1. **TLE fetch in the app:** a "Fetch" button in the Satellites section that gets the amateur satellite group from CelesTrak's published GP data (its documented URL for the amateur group in TLE format; check with one `curl -sI` that it answers a browser's cross-origin request, and if it doesn't, say so and keep the paste and the file), lists the sets with a tick box each, and sends the ticked ones with SAT_SET as a paste does; the fetch time kept in the browser, the section saying the sets' age and asking for a fetch past 7 days. No other network call; nothing about the operator in the request. `web/test/` cases for the parse of a fetched group and the age rule, with a made-up response.
2. **The next passes on the radio:** a SAT LIST menu item (or a pop-up, whichever the fork's other lists use) showing each stored set's name with its next pass (rise time in UTC, maximum elevation, and "now" during a pass), from the pass finder in the main loop at most once a minute, never in the audio interrupt; choosing one starts tracking it as SAT_CTL does. No observer position: the list says so. `test_menuwalk` cases; a host test of the list's text if the glue has one, else say how the device run checks it.
3. **SDP4, the plan only:** two lines in the report: which amateur satellites in the fetched group have periods over 225 minutes (deep space, refused today) and whether any is worth SDP4.

## Leave alone

The TX path, the key-up check and every protection, the store's existing rows, sectors 0, 14 and 15, the serial EEPROM, `tools/swd/`. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch files under `$CLAUDE_JOB_DIR/tmp/s2-*`.

## Checks

By-name host tests any time (`test_sat`, `test_menuwalk`, `test_oproto`, any you touch; `make -s -C firmware check` once at the end) and `node --test web/test/`. The coordinator's merge checks hold the build lock: don't run `tools/build-uhsdr.sh`, `merge-check.sh` or panelsim. A syntax check of the changed fork files is allowed without the lock: each file's compile command from the image's `make -B -n` (as `tools/check-boolorder.py` gets them; its `main` shows how) with `-fsyntax-only`, with the full, the RX-only and the generic image's flags, all files in one script call, never a full make. A syntax check can't see a link error: a shared UHSDR file that calls a PMR-171 symbol keeps the call inside `#ifdef PMR171_BOARD` with UHSDR's code in the `#else`, a new source file goes in the Makefile's list for every image that calls it, and a new fork symbol the panel shows needs a stub in `tools/panelsim/main/stubs.c` (`docs/working.md`). Hand back the build commands as not run. Commit and push after each item, the fork first (`git push -q -u origin sat-2` the first time in each). One commit per change: never a test file in the report's commit.

## Report

Add a "sat-2" section to `docs/reports/sat-track.md` and rewrite its Next, keeping the file at most 40 lines: each item with commits and tests (by name, with counts); the SDP4 plan; Next (the ARM builds, panelsim, a receive-only device run). Branches pushed (the fork first). Hand back at most 4 lines.
