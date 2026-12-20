# fx25-wire: the radio's packet decoder receives FX.25

Branch `fx25-wire`, from `fx25-rx` at 1505c356 (#181). Written 19 Dec 2026.

## Done
- 502d54f6: the decoder's APRS path (`decrx_feed`, DECRX_APRS) takes its frames from `pk_rx_bit` instead of `hdlc_rx_bit`, so plain AX.25 and FX.25 both come out of `decrx_packet_frame`. The union member is now `struct { struct afsk_demod m; struct pk_rx r; } pkt`. `firmware/Makefile` (DECRX) and `uhsdr/mchf-eclipse/Makefile` gain `packet/rs.c il2p.c fx25.c pktrx.c`.
- IL2P stays out: `struct pk_rx` gains `il2p_off` (0 from `pk_rx_init`, so other users keep IL2P); `pk_rx_bit` skips `il2p_rx_level` when it is set, and `decrx_open` sets it.
- Plain AX.25 is unchanged for consumers: the same callback, the same record (decoder 0x98, kind 0, port 0, flags 0, the frame), the same screen line, in the order frames end. An FX.25 frame takes the same route. When the deframer already passed the frame inside an FX.25 block, the FX.25 copy is dropped (#181's `fx25_dups`).

## Consumers of decoded packets (all fed by `decrx_packet_frame`)
1. The decoder's screen: one line per frame through the text callback.
2. The PACKET record, taken by `push_rec` in `pmr171_dec_glue.c`, which passes it on to:
   frequency hopping's sync (`Pmr171Hop_FrameRx`), Crypt receive and the Target ID filter (`Pmr171Crypt_Open`),
   the APRS app (`Pmr171Aprs_FrameRx`), KISS (`Pmr171Oproto_KissOut`) and the app link (`OP_PACKET`).
No other code on the radio calls `hdlc_rx_bit` (grep of `firmware/` and `uhsdr/`).
"Came by FX.25" could only reach the app link or KISS through a new value in PACKET's flags byte, which would change the protocol, so nothing was changed there.

## Tests (on 502d54f6, host)
test_decrx ok (0 failures), with new `t_fx25`: the APRS frame in an FX.25 block (tag 1, 16 parity bytes) as AFSK audio through the ring and both half-band stages. Clean: one record and one screen line (the FX.25 copy counted as a duplicate). With 6 bytes wrong: one record, which the plain decoder before 502d54f6 can't give (FCS fails; the test checks `fx25.frames` 1 and `fixed` at least 1). IL2P audio gives no record with IL2P off, and one with it on (so the check isn't empty). The plain AX.25 test `t_aprs` is unchanged and passes.
test_fx25 255 checks 0 failed; test_il2p 1081 checks 0 failed; test_packet 0 failed.

## Owed
- Both images were started through `tools/build-uhsdr.sh` at 23:14 UTC, once the merge check had ended; their result is in the hand-back, not here.
- RAM, sizes compiled for the M7 (`arm-none-eabi-gcc -mcpu=cortex-m7`): afsk_demod 160, hdlc_rx 344, pk_rx 1624 (il2p_rx 736 of it, unused here), NavTex 248, DSC 320, Hell 144. The packet member was already the union's largest, so `struct decrx` (`static struct decrx D` in the glue, .bss) grows by 1280 B, to 4992 B. Stack: `pk_rx_bit` adds a 12-byte context struct (three 32-bit pointers); the 352-byte AX.25 frame stays static. Leaving `il2p_rx` out of the decoder's receiver would save 736 B, at the cost of a second receive struct.

## Feeding IL2P later (the owner's Q80)
One line: `decrx_open` stops setting `il2p_off`. Its RAM is already in `struct pk_rx`. Open questions for it: what the record's flags byte says for an IL2P frame at the lower FEC level (#180's `PK_RX_LOW_FEC`), and whether that is a protocol change for the app link and KISS.

## Conflict with #180 (base `il2p-3`)
Whichever of #180 and this branch merges second must, in `firmware/packet/pktrx.[ch]`:
1. Keep #180's `pk_frame_cb` (with `flags`) and `PK_RX_LOW_FEC`, and #181's FX.25 fields plus `il2p_off` in `struct pk_rx`.
2. Use one context struct holding `cb`, `ctx`, the `pk_rx` (for the FX.25 duplicate check) and the IL2P receiver: `from_hdlc` clears `il2p->low`, records the frame while FX.25 is busy, and passes flags 0; `from_fx25` drops duplicates and passes flags 0 (Aram's check); `from_il2p` passes `PK_RX_LOW_FEC` when `low` is set.
3. Keep `if (!r->il2p_off)` around the `il2p_rx_level` call, now with `from_il2p`.
4. In `firmware/decrx/decrx.c`, `pk_rx_bit` then wants a `pk_frame_cb`: add a four-argument wrapper that calls `decrx_packet_frame` and ignores `flags` (always 0 with IL2P off), and run test_decrx, test_fx25 and test_il2p.

## Next
Run `tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-rx` once no merge check runs; read `D` and the union's size from the map against fx25-rx's; fill in RAM above.
