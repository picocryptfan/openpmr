# wefax-core: weather fax receive as a host core (coverage row "WeFax, weather fax", roadmap 78)

Agent: pmr171-dev, Opus high (a modem a later job puts on the radio). Call budget 36, hard: about 5 for reading, 16 for item 1, 8 for item 2, 3 for item 3, the last 4 for the report. Items in this order; stop an item that grows past its share plus 3 and put it in Next. Written 3 Dec 2026 08:09 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/wefax-core`, branch `wefax-core` in main (from `sstv-core`, 3b3c6e3, not yet merged to master). The fork is not changed. The owner's goal: every ham need met by the radio and a phone or laptop with no other software. `docs/coverage.md` (search "WeFax") says: the radio decodes and shows a scaled copy, the full picture streams to the web app; fax schedules. Read `docs/reports/sstv.md` (short): the SSTV core's API, its block feed, tone measurement and tests are the pattern to follow, and reuse its pieces where they fit rather than copy them. Search, don't read whole files: `firmware/sstv/sstv_rx.c` (how it measures the tone frequency per sample), `firmware/decrx/decrx.h` (the audio rate and block size), `firmware/Makefile` (the SSTV lines).

## What to do

1. **Receive:** `firmware/wefax/`: a decoder fed audio blocks at the decoder rate, from the published broadcast parameters in our own code: 1900 Hz centre, black 1500 Hz and white 2300 Hz; the start tone for IOC 576 and 288 and the stop tone; the phasing lines that set the line start; 60, 90, 120 and 240 lines a minute; grey scale out to a row callback at a width the caller picks (the full 1809 pixels of IOC 576 for the app, 320 for the screen), a line buffer only. Slant correction for a sample-rate error up to 0.2 percent, and a tuning offset of up to 100 Hz taken out from the start tone. Tests: a made-up chart sent by a test-only encoder (start tone, phasing, lines, stop tone), decoded clean, with white noise at 10 dB SNR in a 3 kHz band, with a 0.1 percent rate error and with a 60 Hz offset: mean grey error, line-start error in pixels and slant left, with limits you justify; the start and stop tones found and refused when absent.
2. **Without the start tone:** the decoder locks from the phasing lines alone when tuned in mid-broadcast (the operator's usual case), or from the picture's own line-start edge if no phasing comes; a test for each.
3. **The plan, not the code:** a short section in the report: the glue on the radio (the decoder list beside SSTV, the scaled copy drawn as lines arrive), the web app's part (the full picture streamed and saved, a schedule list of stations and times the operator enters), and RAM and CPU at the audio rate.

## Leave alone

The fork (`uhsdr/`), the TX path, the store's format, sectors 0, 14 and 15, the serial EEPROM, `tools/swd/`, `web/`, `firmware/sstv/` but reading (another job, sstv-glue, works on it in the fork; if a shared piece must move out of `sstv/`, say so in Next instead). Don't touch `STATUS.md` or `docs/status-archive.md`. No code copied from other fax programs (licences unchecked): the published broadcast parameters only. Scratch files under `$CLAUDE_JOB_DIR/tmp/wf-*`.

## Checks

By-name host tests any time (`test_wefax` and any you add, `test_sstv`); skip `make test` (test_flash_store is slow), but run `make -s -C firmware check` once at the end. The coordinator's merge checks hold the build lock: don't run `tools/build-uhsdr.sh`, `merge-check.sh` or panelsim. Commit and push after each item (`git push -q -u origin wefax-core` the first time). One commit per change: never a test file in the report's commit.

## Report

`docs/reports/wefax.md`, at most 30 lines: the core's API in a few lines, the parameters and their source, the test cases by name with counts and the measured errors, RAM and CPU, the plan (item 3), and Next. Set the coverage row's status to say the core is in, host-tested. Branch pushed. Hand back at most 4 lines.
