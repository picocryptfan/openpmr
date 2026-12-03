# sat-doppler: the satellite pass and Doppler core, host only (coverage row 63)

Agent: pmr171-dev, Opus high (orbit maths a later device job will trust). Call budget 34, hard: about 5 for reading, 14 for item 1, 8 for item 2, 3 for item 3, the last 4 for the report. Items in this order; stop an item that grows past its share plus 3 and put it in Next. Written 3 Dec 2026 07:10 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/sat-doppler`, branch `sat-doppler` in main (from master f9785cc). The fork is not changed in this job. The owner's goal: every ham need met by the radio and a phone or laptop with no other software; `docs/coverage.md` rows 55 and 56 (search "satellites") are this core's users. Search, don't read whole files: how a host core is laid out and tested (`firmware/wspr/` and `firmware/gps/` for the layout, `firmware/Makefile` for how a core and its `test/test_*.c` are added, `firmware/test/` for the CHECK style), what `firmware/gps/gps.h` gives (UTC time, latitude, longitude, height), and how `firmware/third_party/` keeps a library with its LICENSE.

## What to do

1. **SGP4 and the TLE:** `firmware/sat/`: parse a two-line element set (checksums checked, bad lines refused), and propagate it with SGP4 (near-earth; deep-space SDP4 too if it fits the share, else refuse a deep-space TLE plainly and put SDP4 in Next) to a position and velocity in TEME. Either write it from the published model (Spacetrack Report 3 and Vallado's 2006 revision) or keep an MIT, BSD or public-domain C version under `third_party/` with its LICENSE (say which and why); no GPL code here. Single precision is not enough: say what the ARM build will pay for doubles. Tests against the published verification cases for a near-earth satellite (position within 1 m of the reference at several times), a TLE with a bad checksum refused, and an epoch-year rollover.
2. **Look angles and Doppler:** from the GPS fix (time, latitude, longitude, height), the satellite's azimuth, elevation, range and range rate, and the Doppler on a given downlink and uplink frequency (receive shifted up as it approaches, transmit pre-shifted the other way), in whole hertz with the rounding said. A pass finder: the next rise, the peak and the set above a given elevation in a window, by a coarse step and a refine. Tests: a hand-checked geometry case (a satellite straight overhead: elevation 90, range rate 0 at the peak), Doppler's sign on approach and departure, and a pass found and timed within a few seconds of a reference you compute another way in the test (say how).
3. **The wiring plan, not the code:** a short section in the report: how the radio would use this (TLEs sent from the web app over the protocol, a menu or app choice of satellite, the retune rate on the dial and the TX frequency, what full-duplex the radio has or lacks for a satellite's uplink and downlink), so the next job's brief can be written from it.

## Leave alone

The fork (`uhsdr/`), the TX path, the store's format, sectors 0, 14 and 15, the serial EEPROM, `tools/swd/`, `web/`. No device, no `openocd`, no USB serial port. Other jobs work in the hop and crypt glue, the DSP pop-up and the release name: none of them is in `firmware/sat/`. Don't touch `STATUS.md` or `docs/status-archive.md`. No TLE fetched from the internet: use the published verification TLEs or made-up ones. Scratch files under `$CLAUDE_JOB_DIR/tmp/sd-*`.

## Checks

By-name host tests any time (`test_sat` and any you add; `make -s -C firmware check test` is allowed, host only, no lock). The coordinator's merge checks hold the build lock: don't run `tools/build-uhsdr.sh`, `merge-check.sh` or panelsim. Commit and push after each item (`git push -q -u origin sat-doppler` the first time). One commit per change: never a test file in the report's commit.

## Report

`docs/reports/sat-doppler.md`, at most 30 lines: the core's API in a few lines, where SGP4 came from and its licence, the test cases by name with counts and the errors against the references, the doubles' cost, the wiring plan (item 3), and Next. Set coverage rows 55 and 56's status to say the core is in, host-tested. Branch pushed. Hand back at most 4 lines.
