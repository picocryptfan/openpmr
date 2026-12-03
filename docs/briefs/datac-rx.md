# datac-rx: DATAC4's LDPC loss closed, and `firmware/datac` receiving with our decoder (ARQ design job 2, second part)

Agent: pmr171-dev, Opus high (a modem the radio will run). Call budget 44, hard: about 4 for reading, 14 for item 1, 20 for item 2, the last 6 for the report. Items in this order; stop an item that grows past its share plus 3 and put it in Next. Written 3 Dec 2026 10:52 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/datac-rx`, branch `datac-rx` in main (from `datac-ldpc`, 5a18e2e) and the fork (`uhsdr/`, from `pmr171`; not changed). Read `docs/reports/datac-ldpc.md` (30 lines: the decoder, the table, DATAC4's 0.53 dB loss at line 15 with the untried ideas, Next). Search, don't read whole files: `firmware/datac/ldpc16.h`, `firmware/datac/datac.c` (`freedv_open` at line 26, `freedv_rawdatarx` at line 68), and in `firmware/third_party/codec2/src/` how `freedv_rawdatarx` reaches `ofdm_demod`, `symbols_to_llrs` and `run_ldpc_decoder` for the data modes (`freedv_api.c`, `freedv_data_raw_xxx.c` or its equivalent, `ofdm.c`), and the frame's CRC16 check.

## What to do

1. **DATAC4's loss:** try, in this order, until DATAC4 is within 0.3 dB of codec2's at 10 % frame error without making another mode worse than 0.3 dB: self-corrected min-sum (a sign bit an edge: say its RAM cost), a scale tuned for DATAC4 alone (a per-code table), a higher cap for this short code. Each try a line in the report with its loss. If one closes it, `run-ldpc16` joins `make test` (under 5 s). If none does, say so with the best figure, and leave it out.
2. **`firmware/datac` on ours:** its receive runs codec2's demodulator and our decoder, through codec2's lower-level OFDM API (no change to the submodule: the calls `freedv_rawdatarx` makes, made from `datac.c` with ours in place of `run_ldpc_decoder`), behind one compile-time switch so codec2's path still builds for comparison. `test_datac`'s loopbacks pass on both paths. A by-name target that receives the same seeded noisy bursts on both paths at 3 SNRs for DATAC4, DATAC3 and DATAC1: frames heard by each, PC time each, and the heap peak each from `datac_heap.c`. Codec2's LDPC tables and graph are no longer built on our path: say what of the 731 KB for DATAC1 is gone and what is left (the demodulator's own buffers are job 3's).

## Leave alone

The fork (`uhsdr/`), `firmware/third_party/codec2` (the submodule stays at its pin: nothing edited in it), the TX path (`datac`'s send stays codec2's), `firmware/arq/` (another job's: its tests must still pass, they use `datac`'s API, so keep that API), `firmware/oproto/`, the store's format, sectors 0, 14 and 15, the serial EEPROM, `tools/swd/`, `web/`. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md` or `docs/status-archive.md`. No codec2 code copied into our files. Scratch files under `$CLAUDE_JOB_DIR/tmp/dr-*`, never `/tmp`. Stop every run you start before you hand back.

## Checks

By-name host tests any time (`test_datac`, `run-ldpc16`, the new target); host builds of codec2 at `-j2` (the machine is shared). Skip `make test` (test_flash_store is slow), but run `make -s -C firmware check` once at the end. The coordinator's merge checks hold the build lock: no `tools/build-uhsdr.sh`, `merge-check.sh` or panelsim. Commit and push after each item (`git push -q -u origin datac-rx` the first time). One commit per change: never a test file in the report's commit.

## Report

Add a "datac-rx" section to `docs/reports/datac-ldpc.md`, at most 14 lines, keeping the file at most 46: each try at DATAC4 with its loss, the switch and how the receive path runs now, the two-path table (mode, SNR, frames heard each, PC time each, heap peak each), what's left of the RAM, Next (job 3: the lean receiver state and the FFT acquisition, which wait on the owner's choice in STATUS Waiting on me 30e). Branch pushed. Hand back at most 4 lines.
