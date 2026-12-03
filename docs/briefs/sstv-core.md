# sstv-core: SSTV receive and send as a host core (coverage row "SSTV receive and send", roadmap 66)

Agent: pmr171-dev, Opus high (a modem a later job puts on the radio). Call budget 40, hard: about 5 for reading, 14 for item 1, 12 for item 2, 5 for item 3, the last 4 for the report. Items in this order; stop an item that grows past its share plus 3 and put it in Next. Written 3 Dec 2026 07:49 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/sstv-core`, branch `sstv-core` in main (from master 5e5d1c5). The fork is not changed. The owner's goal: every ham need met by the radio and a phone or laptop with no other software. `docs/coverage.md` (search "SSTV") says: decode line by line to the screen and the SPI flash, send stored pictures, the web app moves pictures. Search, don't read whole files: how a host modem is laid out and tested (`firmware/navtex/` or `firmware/hell/` for a demodulator fed audio blocks, `firmware/arena/` for memory, `firmware/Makefile` for adding a core and `test/test_*.c`), the audio rate and block size the decoder glue feeds (`firmware/decrx/decrx.h`), and the screen's size and pixel format (`docs/hardware-reference.md`, search "ST7789" or "320").

## What to do

1. **Send:** `firmware/sstv/`: the VIS header and the line timing for Martin M1, Scottie S1 and Robot 36 (and PD120 if it fits), written from the modes' published timings in our own code, phase-continuous tone synthesis at the decoder's audio rate, fed a row at a time from an RGB565 (or the screen's format) source so a picture needn't sit in RAM. Tests: the VIS bits and the total time of each mode within 1 ms of the published figure.
2. **Receive:** VIS detection (with its parity), sync on each line's sync pulse with slant correction for a sample-rate error up to 0.2 percent, and pixel decode to a row callback, in blocks as the decoder glue gives them; RAM stated (a line buffer, never the whole picture). Tests: send then receive a made-up picture for each mode, clean, with white noise at 10 dB SNR in a 3 kHz band, and with a 0.1 percent rate error: mean pixel error per channel and the slant left, with limits you justify; a VIS with a bad parity refused.
3. **The plan, not the code:** a short section in the report: where the glue goes on the radio (the decoder list, the screen as lines arrive, saving to the SPI flash), the send path (a stored picture, the TX audio, a key-up the owner does), the web app's part (pictures to and from the phone over the protocol), and the memory and CPU it needs at the audio rate.

## Leave alone

The fork (`uhsdr/`), the TX path, the store's format, sectors 0, 14 and 15, the serial EEPROM, `tools/swd/`, `web/`. No device, no `openocd`, no USB serial port. Another job works in the fork's audio path and `firmware/audiofx/`. Don't touch `STATUS.md` or `docs/status-archive.md`. No code copied from other SSTV programs (licences unchecked): the published mode timings only. Scratch files under `$CLAUDE_JOB_DIR/tmp/ss-*`.

## Checks

By-name host tests any time (`test_sstv` and any you add); skip `make test` (test_flash_store is slow), but run `make -s -C firmware check` once at the end. The coordinator's merge checks hold the build lock: don't run `tools/build-uhsdr.sh`, `merge-check.sh` or panelsim. Commit and push after each item (`git push -q -u origin sstv-core` the first time). One commit per change: never a test file in the report's commit.

## Report

`docs/reports/sstv.md`, at most 30 lines: the core's API in a few lines, the modes and their timings' source, the test cases by name with counts and the measured errors, RAM and CPU, the plan (item 3), and Next. Set the coverage row's status to say the core is in, host-tested. Branch pushed. Hand back at most 4 lines.
