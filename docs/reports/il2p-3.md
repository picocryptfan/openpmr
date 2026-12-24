# il2p-3: receive IL2P frames sent at the lower FEC level

Brief: il2p-3 (19 Dec 2026). Branch `il2p-3` from `il2p` at 40aa0bdb (#170). Host only, no radio, no firmware build.
Code commit: 603eb20f. Result: not done. `test_il2p` fails 1 check of 1158 (see Finding).

## What changed
- `il2p.c`: a header with byte 0 bit 7 = 0 is now decoded at the lower level, by Aram's measured rule (#170, Dire Wolf 1.8.1, payloads of 2 to 257 bytes): blocks of up to 247 bytes, parity bytes a block `2 * (small / 62 + 1)`, the same for every block. One function (`lay_out`) gives the block split and parity for both levels.
- Done as at the higher level, because they weren't measured (said so in the code comment too): a 1-byte payload; payloads over 257 bytes (more blocks, split the same way; nothing past 328 fits here); the larger of two unequal blocks first; the blocks' scrambling and the code's first root (0).
- The 2-parity code is the header's code; the 4, 6 and 8 codes are made on the stack once a frame, so no new static RAM.
- `low_fec` kept, now counting frames decoded at the lower level (they are also in `frames`). Kept because Aram notes the level only matters if stations still send it, and the count shows that.
- Transmit unchanged: always bit 7 = 1, 16 parity bytes. No lower-level encoder in the firmware: the tests build lower-level frames from Aram's table themselves (`mk_low`), so the decoder isn't checked against its own split.

## Tests (`make run-il2p`, on 603eb20f): 1158 checks, 1 failed
- New `test_low_level`: payloads of 2, 61, 62, 123, 124, 185, 186, 247, 248 and 257 bytes, type 1 and type 0 (18 frames, 3 of them two blocks): all decode, each is shorter than at the higher level, 50 trials each of 1 bad byte in the header and 1 in each block were all fixed, and each came out of the bit receiver with `low_fec` 1.
- `test_low_fec` now expects the bit-7 = 0 frame to decode: it and our frame back to back both come out, `low_fec` 1.
- Higher-level checks unchanged and passing, except the one below.

## Finding (needs a decision)
- `test_il2p.c:376`, `taken == 0`, fails: of 2,000,000 random headers, every 1024th one that is sound gets 360 random payload bytes; 1 of those was taken as a frame (counted by a copy of the test with a print, not committed). It passed on 40aa0bdb (Aram: 1081 of 1081).
- Not checked which header type or size it was. The lower level has 2 to 8 parity bytes a block and no CRC, so random bytes after a sound header can pass far more easily than with 16; that is the likely cause, not confirmed.
- I did not weaken the check. Options for the coordinator: (a) refuse a lower-level frame unless its AX.25 address field is well formed (there's no AX.25 parser in `ax25.h` yet); (b) keep refusing the lower level, as #170 does; (c) accept the false-frame rate and change the check, after measuring it.

## Sizes (M7, `-std=c11 -Os -mcpu=cortex-m7 -mthumb`, il2p.o)
- Code 2882 to 2974 B (+92). Static RAM 135 B, unchanged; `struct il2p_rx` unchanged.
- Stack (`-fstack-usage`): `il2p_decode` 352 to 432 B, `il2p_rx_level` 72 to 88 B.

## Docs made out of date
- `docs/reports/il2p.md` item 4 (lower level refused) and the `low_fec` line in its Tests section.

Next: see il2p-4 below.

## il2p-4: lower-level frames need a sound AX.25 head (19 Dec 2026)
- Cause confirmed (a copy of the test with a print, not committed): the frame taken was type 0, lower level (bit 7 = 0), count 60, one block with 2 parity bytes.
- 4bc14f14, 7bfd1f87: a frame decoded at the lower level is taken only when `low_frame_ok` passes: `ax25_addr_len` (new in `ax25.c`, now also used by `ax25_decode`: 2 to 10 addresses, the extension bit on the last only, callsigns of `A`-`Z` and `0`-`9` with trailing space padding and at least one character, a control byte after), a control byte of a known type (I; S; a U type IL2P's header carries, or SABME) and, for UI, a PID IL2P's header carries (`pid_code`: 0x01, 0x06, 0x07, 0x08, 0xCC to 0xCF, 0xF0). The higher level is unchanged.
- Type 1: both callsigns were already held to the same rules by `call_ok` in the header; the rebuilt frame then goes through the same check.
- Aram's Dire Wolf 1.8.1 pass (control 0x03 to 0x0B, PID 0xF0 to 0x74, addresses intact): refused, tested.
- Counter `bad_ax25` in `struct il2p_rx`: lower-level frames whose blocks decoded but whose AX.25 head failed. Flag `low` in `struct il2p_rx`: 1 while the frame handed to the callback, and until the next one, was decoded at the lower level. `low` sits in a padding byte; the struct is 740 B (was 736, +4 for the counter; checked by the test). `il2p_decode` itself gives no flag.
- Choices: I-frame PIDs are not checked (the request named UI only); SABME is taken though IL2P's header can't carry it.
- New `test_low_addr`: type 0 frames with no path, 2 and 8 digipeaters, 16 to 328 bytes, at the lower level decode and leave the receiver with `low` 1 (the higher-level copy with `low` 0); random payloads in sound blocks behind a sound type 0 header are all refused and counted in `bad_ax25`; edited frames are all refused (a bad character, lower case, a space first, a space inside, no character, the extension bit on the first address, missing on the last, on a callsign byte, a character after the padding, Aram's pass, control 0x0B alone, PID 0x74 alone). `test_low_level` now also checks `bad_ax25` 0 and `low` 1. `taken == 0` is unchanged and passes.
- lower level: 5400 random payloads behind a sound header, 0 taken; 324 bad AX.25 heads, 0 taken
- My own first test case was wrong: the extension bit on the address before the last makes, with digipeaters, a shorter well-formed field (17 of 243 taken); replaced by a character after the padding.
- `make run-il2p` on 7bfd1f87: 1243 checks, 0 failed. Host only, no firmware build.
- Sizes as above (M7, il2p.o): code 2974 to 3122 B, static RAM 135 B; stack `il2p_decode`'s work (decode.part.0) 432 to 432 B, `il2p_decode` 40 B, `il2p_rx_level` 88 to 96 B. ax25.o code 1826 to 1874 B, `ax25_addr_len` stack 40 B.
- Not covered: a random type 1 payload behind a sound type 1 header is still taken (its info is free-form, its addresses come from the checked header).
- Follow-ups, not this job: show the lower-level mark in the displays; any setting for it; carry `low` through `pktrx` to the packet display and KISS.

Next: Aram's 256 `-I 0` files through this receiver are the next check.
