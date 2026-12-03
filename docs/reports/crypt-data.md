# crypt-data: sealed packet, APRS-style and chat, the replay window, CRYPT_STATE, test 5

Branch `crypt-data` (main repository only), from master 401d211. Brief: `docs/briefs/crypt-data.md`.

## Done
- Item 1, `firmware/cryptdata/` (88d1bcf; design line b43443a): the data frame as designed, version 1 and slot (1 byte: 0x10 + slot), key id 2, session 8, ciphertext, tag 16: 27 bytes. Key = HKDF(master, `data`); nonce = session and chunk counter (`rng_nonce`). The tag covers the 11 header bytes and the AX.25 source and destination (call, SSID; not the digipeater path, which digipeaters rewrite).
- OWN ID and Target ID: the sealed plaintext's first two bytes, then a third, the message's chunk count (1-16), so 30 bytes in all on a one-frame message. Written into the design's Formats line.
- Chunks: a message of up to 16 frames (3616 bytes of chat) shares one session; the chunk number is the counter, found by the receiver trying 0-15 until the tag holds (a forged frame costs 16 tag checks).
- Replay window: per key, the last 64 sessions with a mask of the chunks seen; a repeat is dropped and counted (`replays`).
- Uses: a plain sealed UI frame (226 bytes of payload), APRS-style (`{{S` and the frame in base91, 4 bytes to 5 characters, 172 bytes of payload), chat (up to 16 frames, reassembled in any order by `cryptdata_msg_add`). Packet's frame format is unchanged.
- An RNG fault refuses each use with `CD_ERR_RNG`, counted in the RNG's faults.

- Item 2, CRYPT_STATE (0xA5, a radio push under crypt bit 19, 16 bytes, little-endian like the rest): u8 on, u8 slot, u16 key id, u8 last receive (0 none, 1 clear, 2 sealed, 3 unknown id, 4 failed tag, 5 replay, 6 clear dropped: cryptdata's kinds), u16 its key id, u8 its OWN ID, u32 failed tags, u32 replays. `oproto.h`/`.c`, `web/oproto.js`, `docs/protocol.md` (a row after HOP_STATE). No message carries a key. 767146c, ab7ca70.

- Item 3, `firmware/test/test_cryptdata.c` (88d1bcf): round trips (plain, APRS-style after a digipeater rewrite, chat, 600 bytes in 3 chunks out of order, 16 chunks), every flipped bit (version: clear, key id: unknown, else failed tag), moved destination and source SSID, key not held, replays and the 64-session window, RNG fault on each use, sealed only, Target ID, RFC 8439 2.8.2 through `cryptdata_aead`. With the address dropped from the seal and the replay check off, 81 of 142 fail. No change to `firmware/crypt/` or `keyslot/`.

## Defaults chosen
- `{{S`: APRS's user-defined format with `{` as the id, which I take to be the experimental one (a guess to check against APRS 1.01 chapter 18).
- base91 in groups of 4 bytes (+25 %), not basE91's variable groups (+23 %).

## Tests
- `test_cryptdata`: 142 checks, 0 failed. `test_oproto`: 0 failed (80 good, 62 bad vectors; `t_crypt_state` added). `node --test web/test/`: 94 of 94. `test_crypt`: 126 checks, 0 failed. All on 767146c (the code; later commits are docs). `make check test` not run (build lock): due at the merge.

## Next
- Fork glue: seal on send (plain, APRS-style, chat through `cryptdata_*_seal` when Crypt is on), open on receive (`cryptdata_ax25_open`, the Target ID filter on `for_us`), CRYPT_STATE sent from `cryptdata_rx` (who sends it is the glue's job), the status bar's lock with the key id and the receive line ("sealed 3F2A, OWN 12", "key not held", failed-tag count); `cryptdata_keys_load` after each KEY_SET or KEY_CLEAR.
- The RNG clock and RNGEN on the radio (`rng_h7_read32` needs them).
- On-air test once the owner answers Waiting on me 22.
- `docs/protocol.md`'s version paragraph still says 0xA5 is held, and cap bit 19 is missing from its list: left for the merge, since hop-sync edits those lines.
- crypt and keyslot lack nothing for this job.
