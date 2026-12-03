# arq-lean: the ARQ's memory made the caller's, the ARQ over the data modems, and held messages (ARQ design job 4, second part)

Agent: pmr171-dev, Opus high (a protocol the radio will key TX for, later). Call budget 42, hard: about 4 for reading, 10 for item 1, 14 for item 2, 10 for item 3, the last 4 for the report. Items in this order; stop an item that grows past its share plus 3 and put it in Next. Written 3 Dec 2026 10:33 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/arq-lean`, branch `arq-lean` in main (from `arq-host`, 398796b) and the fork (`uhsdr/`, from `pmr171`; not changed). The owner's goal: every ham need met by the radio and a phone or laptop with no other software; data with our own ARQ is part of it. Read `docs/reports/arq-host.md` (30 lines: the API, the tests, Next) and `docs/arq-design.md` §2 "The ARQ" and §4 row 4. Search, don't read whole files: `firmware/arq/arq.h` (`struct arq`, `rx_map` at line 112, `tx_map` at line 157), the two-station harness in `firmware/arq/` tests, `firmware/datac/datac.h` (open, payload bytes, send, receive) and how `test_datac` makes and hears audio, `firmware/cryptdata/cryptdata.h` (`cryptdata_v3_seal_chunk`).

## What to do

1. **The memory is the caller's:** `tx_map` leaves `struct arq` and is given by the caller like `rx_map`; a function says how many bytes a session needs for a largest message (both maps), and `struct arq`'s own size is printed by a test. Every existing test still passes. A test that a session refuses a message larger than the maps it was given.
2. **Over the data modems:** a by-name host target (not `make test`: it is slow) running two `arq` stations through `firmware/datac` audio, not frames as bytes: each frame sent with `datac` in the mode the speed step picks, the audio through a seeded channel (white noise at a set SNR in 3 kHz; a fade if cheap), heard with `datac`'s receive, and the turnaround time the radio would need between TX and RX counted in. A 1 KB message at two SNRs, one where DATAC4 gets through and one where the steps climb: frames, retries, air time and PC time each. Keep the target under 60 s of PC time. If `datac` lacks something the ARQ needs (a frame's air time, a busy flag, a mode switch without reopening), say so in Next and use what it has.
3. **Held messages:** the receiving side keeps partial messages by sender and message id, more than one at a time, in caller-given memory with a set count (resume after the link drops, as §2 says, for each); the oldest goes when the store is full, and a test shows it. Chunk-by-chunk sealing as the app streams a message in (`cryptdata_v3_seal_chunk`), so the radio never holds a whole plain message: a test that a message streamed in chunks arrives the same as one sealed whole.

## Leave alone

The fork (`uhsdr/`), `firmware/datac/` and `firmware/third_party/codec2` (use their API; another job, datac-ldpc, changes `firmware/datac`), the TX path, `firmware/oproto/` (no protocol messages yet: that is job 5), the store's format, sectors 0, 14 and 15, the serial EEPROM, `tools/swd/`, `web/`. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md` or `docs/status-archive.md`. Where §2 is silent, pick, write the choice into §2 in a sentence, and say so in the report. Scratch files under `$CLAUDE_JOB_DIR/tmp/al-*`, never `/tmp`.

## Checks

By-name host tests any time (`test_arq`, the new target, `test_cryptdata` if you touch its callers); host builds of codec2 at `-j2` (the machine is shared). Skip `make test` (test_flash_store is slow), but run `make -s -C firmware check` once at the end. The coordinator's merge checks hold the build lock: no `tools/build-uhsdr.sh`, `merge-check.sh` or panelsim. Commit and push after each item (`git push -q -u origin arq-lean` the first time). One commit per change: never a test file in the report's commit.

## Report

Add an "arq-lean" section to `docs/reports/arq-host.md`, at most 14 lines, keeping the file at most 46: the memory a session needs (bytes, a formula), the over-the-modem results (mode, SNR, frames, retries, air time, PC time, a line each), the held-message store, the choices written into §2, Next (job 5's glue needs: the busy detector, protocol messages). Branch pushed. Hand back at most 4 lines.
