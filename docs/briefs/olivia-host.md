# olivia-host: Olivia and Contestia as a host-tested modem of ours (coverage row 34)

Agent: pmr171-dev, Opus high (a new modem the radio will key TX with later). Call budget 50, hard: about 5 for reading, 16 for item 1, 16 for item 2, 6 for item 3, the last 7 for checks and the report. Items in this order; stop an item that grows past its share plus 3 and put it in Next. Written 3 Dec 2026 13:46 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/olivia-host`, branch `olivia-host` in main (from master ab2e183; the fork is not changed). Why: coverage row 34 (Olivia, Contestia, MFSK, THOR, DominoEX) is planned with no work, and the owner's goal is every ham mode on the radio and a phone or laptop with no other software. This job is the first step: the modem as a portable module in `firmware/olivia/`, like `firmware/ft8/` (the mode arena, `firmware/arena/arena.h`; no allocation outside it). Read `firmware/README.md`'s first 30 lines, `docs/coverage.md` row 34, and search `firmware/ft8/fx.h` and the `ft8` targets in `firmware/Makefile` for the pattern (an `ops`-free core, a host test, a `run-*` target). Don't read whole files you don't need.

The mode's definition: Olivia is 2^n tones (4 to 256) over 125 to 2000 Hz, 64-symbol Walsh-Hadamard blocks, 7-bit characters, a scrambler, Gray-coded tones; Contestia is the same family with 6-bit characters. fldigi's source (GPLv3, as `firmware/` is) may be read to match the constants, scrambler, bit order and tone placement so our signal decodes in fldigi and back; write our own code, and list in the module's header each constant matched and where from. If the network is unreachable, work from the published description and name each constant not checked against fldigi.

## What to do

1. **The sender:** text to audio samples (8 kHz, float or int16, say which and why) for Olivia and Contestia in fldigi's standard pairs (tones/bandwidth: 4/125, 4/250, 8/250, 8/500, 16/500, 16/1000, 32/1000, 64/2000), at a chosen audio centre. A test of each stage (Walsh, scrambler, Gray code, character packing) against values worked by hand or taken from fldigi, and a whole-burst test against a stored checksum.
2. **The receiver:** audio to text, with no mode known in advance beyond the tones/bandwidth pair the operator picks (as fldigi does): the block timing and a frequency offset of at least ±50 Hz found by the decoder. Loopback tests over the sender with white noise at falling SNRs (in 2500 Hz), a time offset and a frequency offset; give the SNR where 90% of characters decode for at least 8/250, 16/500 and 32/1000, beside the figures fldigi's users quote.
3. **The cost on the radio:** the working set in the arena for the largest pair, and the decoder's time a second of audio on the host with a scaled estimate for the M7 at 480 MHz (say how you scaled it). Say whether it fits beside the arena's other users, and what the fork's glue job would need (an arena claim, the audio tap the decoders use, a TEXT source id for the app).

## Leave alone

The fork (`uhsdr/`), `web/`, the protocol, `firmware/` outside `firmware/olivia/`, `firmware/Makefile` (only new targets) and `firmware/test/` (only the new test), `firmware/third_party/`. No fldigi code copied into ours. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch files under `$CLAUDE_JOB_DIR/tmp/ol-*`, never `/tmp`. Stop every run you start before you hand back.

## Checks

The new test by name (`make -C firmware run-olivia` or what you call it), and `make -s -C firmware check` at the end. Skip `make test` (test_flash_store is slow) and `arqmodem`. No `tools/build-uhsdr.sh`, `merge-check.sh` or panelsim (the coordinator's checks hold the build lock). Commit and push after each item (`git push -q -u origin olivia-host` the first time). One commit per change: never a test file in the report's commit.

## Report

`docs/reports/olivia-host.md`, at most 30 lines: the sample format and why, each stage's test, the constants matched against fldigi (or not), the SNR table beside fldigi's quoted figures, the arena and time figures, what the glue job needs, the check counts, Next. Commit it alone. Branch pushed. Hand back at most 4 lines.
