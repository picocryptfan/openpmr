# datac-host: codec2's data modes on the host, first part (ARQ design job 1)

Agent: pmr171-dev, Opus high (a modem the radio will run). Call budget 45, hard: about 5 for reading, 12 for item 1, 14 for item 2, 10 for item 3, the last 4 for the report. Items in this order; stop an item that grows past its share plus 3 and put it in Next. Written 3 Dec 2026 09:34 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/datac-host`, branch `datac-host` in main (from master, 85b109c). The fork is not changed. The owner's goal: every ham need met by the radio and a phone or laptop with no other software; data with our own ARQ is part of it. Read `docs/arq-design.md` §1 "The modems" (lines 5-29) and §4's row 1 (search "datac-host"). Its codec2 figures were written from memory: this job checks them. Search, don't read whole files: how `firmware/third_party/ft8_lib` is pinned (`.gitmodules`, `docs/working.md`) and built into a host test (`firmware/Makefile`, search `ft8_lib`); `firmware/arena/arena.h` (the mode arena's API).

## What to do

1. **codec2 pinned:** upstream codec2 (`https://github.com/drowe67/codec2`) as a submodule at `firmware/third_party/codec2`, pinned to its latest release tag (say which), as ft8_lib is. Its licence (LGPL-2.1) noted where the other third-party licences are. Build its host tools once with cmake into `build/codec2-host/` (gitignored, `-j2`: the machine is shared): `freedv_data_raw_tx`, `freedv_data_raw_rx`, `ch`. The fork's 700D copy stays as it is.
2. **`firmware/datac/`, send and receive:** a small API over codec2's own OFDM and LDPC code for DATAC0, 1, 3, 4 and 13 in burst mode: open a mode (its state from the arena, no malloc on the radio side: a counting allocator on the host is fine for now, say which), bytes to 8 kHz int16 samples with preamble and postamble, samples in blocks to frames out with SNR and a CRC result. Host tests: each mode's send bit for bit against `freedv_data_raw_tx` on the same payload; each mode's own loopback received clean; a frame cut short refused.
3. **The figures:** each mode's peak RAM (the allocator's high-water mark) against the 256 KiB arena, host cycles a frame (relative to FT8's decode in `test_ft8` if that's simple, else wall time), and the floor on AWGN through `ch` for DATAC4, DATAC3 and DATAC1 (packet error rate at three SNRs each). Correct `docs/arq-design.md` §1's table and RAM paragraph to the submodule's own `README_data.md` and these measurements, marking each figure measured or published.

## Leave alone

The fork (`uhsdr/`), the TX path, the store's format, sectors 0, 14 and 15, the serial EEPROM, `tools/swd/`, `web/`, `firmware/oproto/`. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md` or `docs/status-archive.md`. No code copied from codec2 into our files: call it from the submodule. Scratch files under `$CLAUDE_JOB_DIR/tmp/dh-*`.

## Checks

By-name host tests any time (`test_datac` and any you add); skip `make test` (test_flash_store is slow), but run `make -s -C firmware check` once at the end. The coordinator's merge check holds the build lock until about 10:15 UTC: no `tools/build-uhsdr.sh`, `merge-check.sh` or panelsim, and keep the codec2 build at `-j2`. Commit and push after each item (`git push -q -u origin datac-host` the first time). One commit per change: never a test file in the report's commit.

## Report

`docs/reports/datac-host.md`, at most 30 lines: the pinned tag, the API in a few lines, the tests by name with counts, the RAM, cycle and floor figures, what changed in the design doc, and Next (job 2: our int16 layered min-sum decoder to replace codec2's for DATAC1, and the flash it all needs). Branch pushed. Hand back at most 4 lines.
