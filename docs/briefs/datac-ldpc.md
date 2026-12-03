# datac-ldpc: our int16 layered min-sum LDPC decoder for the data modes (ARQ design job 2, first part)

Agent: pmr171-dev, Opus high (a decoder the radio will run). Call budget 44, hard: about 5 for reading, 16 for item 1, 10 for item 2, 9 for item 3, the last 4 for the report. Items in this order; stop an item that grows past its share plus 3 and put it in Next. Written 3 Dec 2026 10:27 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/datac-ldpc`, branch `datac-ldpc` in main (from master, 21bb38d) and the fork (`uhsdr/`, from `pmr171`, d22e1382; not changed). Read `docs/reports/datac-fit.md` §2 and §3 (the LDPC lines: codec2 rebuilds the graph in RAM every frame, 12 bytes an edge, about 30 M cycles a DATAC1 frame at 2.5 iterations, 1.1 G on a failing frame) and `docs/arq-design.md` §1 "RAM and CPU" and §4 row 2. Search, don't read whole files: in `firmware/third_party/codec2/src/`, `mpdecode_core.c` (`run_ldpc_decoder`, `init_c_v_nodes`), `ldpc_codes.c` (which code each DATAC mode uses, its H index tables and their layout), `ldpc_encode_frame` or its equivalent; `firmware/datac/` (how it builds and links codec2 on the host, `datac_heap.c`).

## What to do

1. **The decoder:** `firmware/datac/ldpc16.c` and `.h`, our own code (no codec2 code copied): layered min-sum (normalized or offset, say which and why) with int16 messages, one C2V message an edge and one APP value a variable bit in RAM, the code's index tables used in place from codec2's const arrays (or a repacked const copy generated at build time from them: never a RAM copy), early stop on a satisfied parity check, an iteration cap, no malloc (the caller gives the working memory; a function says how much). Every code the DATAC modes use.
2. **Against codec2's decoder:** a host test that, for each DATAC mode's code, encodes random payloads with codec2's encoder, sends them as BPSK through AWGN at a seeded range of Eb/N0 (at least 4 points across the waterfall), makes LLRs, and decodes with codec2's `run_ldpc_decoder` and with ours: our decoded frames (output bits equal to the payload) at each point, against codec2's; ours never outputs a frame that passes parity but is wrong without counting it; the loss in dB at 10 % frame error, which must be 0.3 dB or less (say plainly if it isn't, and what would close it); iterations used on average. Keep the test under 5 s of PC time; a longer sweep goes in a by-name target, not `make test`.
3. **The radio's costs:** the RAM a decode needs for each mode (ours against codec2's, from `datac_heap.c`); the cycles on the M7 at 400 MHz a frame at the average and at the cap, by the method `docs/reports/datac-fit.md` §2 used (a single-file ARM compile with the toolchain `tools/build-uhsdr.sh` uses, into scratch, the inner loop's instructions counted from `objdump -d`), marked estimate. Then, if the calls allow: `firmware/datac`'s receive using ours in place of codec2's (through codec2's lower-level OFDM API if `freedv_rawdatarx` gives no hook: say which), with `test_datac`'s loopbacks still passing; else put it in Next.

## Leave alone

The fork (`uhsdr/`), `firmware/third_party/codec2` (the submodule stays at its pin: nothing edited in it), the TX path, `firmware/oproto/`, the store's format, sectors 0, 14 and 15, the serial EEPROM, `tools/swd/`, `web/`. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md` or `docs/status-archive.md`. Another job, arq-host, works in `firmware/arq/`: don't touch it. Scratch files under `$CLAUDE_JOB_DIR/tmp/dl-*`.

## Checks

By-name host tests any time (`test_datac`, the one you add); skip `make test` (test_flash_store is slow), but run `make -s -C firmware check` once at the end. The coordinator's merge checks hold the build lock: no `tools/build-uhsdr.sh`, `merge-check.sh` or panelsim; host builds of codec2 at `-j2` (the machine is shared). Commit and push after each item (`git push -q -u origin datac-ldpc` the first time). One commit per change: never a test file in the report's commit.

## Report

`docs/reports/datac-ldpc.md`, at most 30 lines: the decoder's algorithm and API in a few lines, the comparison table (mode, Eb/N0 points, frames decoded by each, the loss in dB, iterations), RAM and M7 cycles a mode (estimates marked), whether `firmware/datac` uses it yet, Next (the FFT acquisition and the lean receiver state, which wait on the owner's choice between our own receiver and a patched codec2: STATUS Waiting on me 30e). Branch pushed. Hand back at most 4 lines.
