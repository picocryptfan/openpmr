# il2p-5: the lower-FEC mark from the IL2P receiver to what shows a packet

Branch `il2p-5`, from `il2p-3` at 1277f3f0. Code commit 1d9875c8.

## Done
- `pk_rx` (firmware/packet/pktrx) now hands each frame on with flags (`pk_frame_cb`). `PK_RX_LOW_FEC` is set only for an IL2P frame at the lower FEC level; HDLC frames and IL2P at the higher level carry 0.
- Aram's bug from testing #179: `il2p_rx.low` stayed set when a plain AX.25 frame followed a lower-level one. `pk_rx` now clears it when the HDLC deframer passes a frame. Its test (in `test_low_fec`) was added with the fix, so it was not run before the fix.
- APRS decoder (firmware/decrx): new `decrx_packet_rx`, which takes `pk_rx`'s flags. A marked frame's screen line starts `[low FEC] ` (at the front, so a long frame's cut can't drop it), and its PACKET record carries `DECRX_PKT_LOW_FEC` (bit 1 of b[1]) for the radio's own use. `decrx_packet_frame` is the same with no flags.
- `pmr171_dec_glue.c`: the app link's PACKET flags take only bit 0 of the record, so the mark never goes out on the link.

## Where the radio shows received packets
1. The decoder text line (decrx, DECODER APRS): marked, as above.
2. The APRS app's lists (`Pmr171Aprs_FrameRx` from `push_rec` in `pmr171_dec_glue.c`, then `aa_rx`): not marked yet. The record carries the bit; marking an entry needs `aa_rx` and the list entries to take a flag and the screen to draw it. Left for a next job.
3. Brief and code differ: no IL2P frame reaches either place today. `decrx_feed` still feeds `hdlc_rx_bit`, not `pk_rx`. Feeding `pk_rx` there would turn on IL2P reception, the lower level included, by default, which is Q80, so it is not done here.

## KISS and the app link
- KISS to a host: no. A KISS data frame has only the port and command nibbles and the frame; a mark would need a new meaning for a port or command, which is a protocol change.
- App link: no. PACKET (0x98) flags define only bit 0, and the doc says other bits are refused (`oproto_packet_check`), so a client may refuse a new bit. Carrying it needs a minor version and a capability bit.

## Tests on 1d9875c8
- test_il2p: 1248 checks, 0 failed. New checks: `test_stream`, where the HDLC and higher-level frames arrive with flags 0; `test_low_fec`, where through `pk_rx` the lower-level frame arrives marked and the higher-level one doesn't, and a plain AX.25 frame after a lower-level one arrives unmarked with `il2p.low` cleared.
- test_decrx: ok, 0 failures. New `t_aprs_low`: a marked frame gives the `[low FEC] ` line and record bit; an unmarked one and an HDLC one give neither.
- Firmware images: not built. A merge check was running (`pgrep -f tools/merge-check.sh`), so both builds are still owed. Until they run, `pmr171_dec_glue.c` has not been compiled.
- Panelsim: not run. No screen a current caller reaches changes.

## Aram's Dire Wolf results (group, 22:49 UTC, on #179 at 1277f3f0)
- Clean: all 340 of Dire Wolf's lower-level frames decoded, at 1200 and 300 Bd, both header types, with addresses and text right. With two unequal blocks the larger goes first; that was unmeasured before and is now measured.
- With noise, 255 frames, one run: at the lower level, 33 right and 5 wrong; at the higher level, 126 right and 1 wrong. That one had wrong SSIDs. The header has only 2 parity bytes at either level, so a damaged header can decode as another valid station. A header error can change who a frame seems to be from, at the higher level too.

## Next
Build both images through `tools/build-uhsdr.sh` once no merge check runs. Then mark the APRS app's entries (item 2). Q80 decides whether `decrx` feeds `pk_rx`.
