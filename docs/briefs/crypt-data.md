# crypt-data: sealed packet, APRS-style and chat, the replay window, CRYPT_STATE, test 5

Agent: pmr171-dev, Opus high (encryption). Call budget 40, hard: about 5 for reading, 14 for item 1, 7 for item 2, 7 for item 3, the last 7 for the checks and the report. Items in priority order; stop an item that grows past its share plus 4 and put it in Next. Written 3 Dec 2026 04:29 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/crypt-data`, branch `crypt-data` (main only; the fork is not changed), from master 401d211 (local; your branch push carries it). Read `docs/hop-crypt-design.md` lines 10-66 (encryption: the cipher, the key, nonces, formats, the stock's settings), 109-141 (settings, protocol, tests) and line 147 (this job); `docs/reports/crypt-core.md` and `docs/reports/crypt-keys.md` (Next sections). Search, don't read whole files: `firmware/crypt/crypt.h` (seal, open, HKDF), `firmware/keyslot/` (the slots, the key id), `firmware/rng/rng.h` (the fault flags), `firmware/packet/ax25.h` and `aprs.h` (the frame and its address fields), `firmware/oproto/oproto.h` and `oproto.c` around HOP_STATE (0xA4) and TUNER_STATE (0xA8), `web/oproto.js` (search `TUNER_STATE`), `docs/protocol.md` (search "TUNER_STATE").

## What to do

1. **Sealed data frame** (`firmware/cryptdata/`, a host-tested module of its own): the design's data frame (version and slot 1 byte, key id 2, session 8, ciphertext, tag 16), key = HKDF(master, `data`), nonce = session 64 bits plus the chunk counter 32. A new session from `firmware/rng` for each message; an RNG fault refuses to seal, with an error of its own. The tag covers the first 11 bytes and, on AX.25, the address fields (as associated data), so a frame moved to other addresses fails. The design doesn't place OWN ID and Target ID in a data frame: carry them as the plaintext's first two bytes (sealed, Target 0 everyone), and add that to the design's Formats line in our words. Open: picks the slot by key id; gives clear, sealed (key id, OWN ID, Target ID), unknown id or failed tag; "sealed only" (the Crypt receive setting) drops clear frames. Replay window: the last 64 sessions per key; a repeat is dropped and counted. Wrappers for the two uses: an APRS-style sealed info field and a chat message, each over `firmware/packet`'s frame without changing its format.
2. **CRYPT_STATE** in `firmware/oproto/`: id 0xA5, a push like HOP_STATE under capability bit 19 (no new bit): on, slot, key id, the last receive (clear, sealed with key id and OWN ID, unknown id, failed tag), the failed-tag and replay counts. Additive. Encode and decode test; `web/oproto.js` decodes it with a `web/test/` case; `docs/protocol.md` in the same words as the other pushes. Who sends it on the radio is the fork glue's job later: say so in Next.
3. **Test 5 and the data half of test 3** (`firmware/test/test_cryptdata.c`): a round trip per use (plain frame, APRS-style, chat, a message spanning chunks); one flipped bit anywhere fails the tag; a moved address fails; a wrong key id gives unknown id; a replayed session is dropped; an RNG fault refuses; sealed only drops clear; RFC 8439's AEAD vector still passes through the frame's seal (no change to `firmware/crypt/`).

Keys stay write-only (no message carries a master or sub-key back); no on-air tests (`STATUS.md` Waiting on me 22's defaults).

## Leave alone

The fork, `firmware/crypt/` and `firmware/keyslot/` (read only; say in Next anything they lack), `firmware/hop/`, the store format, the flash, the serial EEPROM, `tools/swd/`. No device, no USB serial port. Another job, hop-sync, works in `firmware/hop/`, `firmware/oproto/` (TIME_SET 0xA6), `web/oproto.js` and `docs/protocol.md`: add your lines beside the others' so a merge keeps both (in `oproto.h` put 0xA5 on its own line after `OP_KEY_CLEAR`'s line), and in `firmware/Makefile` add your block after the crypt block. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch files under `$CLAUDE_JOB_DIR/tmp/cd-*`.

## Checks

The build lock is held by the coordinator's merge check: run no build that takes it, no `make check test`, no panelsim. By-name host tests only (`test_cryptdata`, `test_oproto`, `test_crypt`, any you touch, through `make -s -C firmware run-<name>` or the test's own target) and `node --test web/test/`, each in the foreground with a `timeout` above its length. Commit and push after each item (`git push -q -u origin crypt-data` the first time).

## Report

`docs/reports/crypt-data.md`, at most 25 lines: the frame and its overhead in bytes, where OWN ID and Target ID sit, the replay window, CRYPT_STATE's fields, tests by name with counts, commits, Next (the fork glue: seal on send, open on receive, sending CRYPT_STATE, the status bar's lock and the receive line; the RNG clock on the radio; the on-air test once the owner answers 22). Branch pushed. Hand back at most 4 lines.
