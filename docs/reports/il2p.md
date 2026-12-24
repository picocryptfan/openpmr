# IL2P framing in the packet core (host)

Job brief: IL2P framing with error correction, host only (19 Dec 2026). Branch `il2p`, from `origin/master` at 4ba3bc82.
Code commit: cabb79e5; FEC level bit (brief il2p-2, 19 Dec 2026): 8cd14199. Worked from the IL2P draft v0.6 (16 March 2024, 8 pages) alone; no other project's code or text.

## What's there
- `firmware/packet/rs.c/.h`: Reed-Solomon over GF(2^8), field polynomial 0x11D, primitive element 2, any even parity count up to 64 and any first root, shortened blocks. FX.25 can use the same file. A block that can't be corrected comes back untouched, and the decoder re-checks every block it corrects before passing it on.
- `firmware/packet/il2p.c/.h`: header types 0 and 1, the scrambler from the draft's two shift-register drawings, payload blocks of up to 239 bytes with 16 parity bytes, sync word 0xF15E48. Encode, decode, line levels for `afsk_mod`, and a bit receiver that matches the sync word with 1 bit wrong, in either polarity.
- `firmware/packet/pktrx.c/.h`: one receive path. Each data bit from `afsk_demod_feed` goes to the HDLC deframer unchanged and, turned back into a line level, to the IL2P receiver. Both give AX.25 frames without FCS through the same callback. `pk_tx_build` sends plain AX.25 unless the caller asks for IL2P.
- Type 1 is used only when the frame comes back from it byte for byte. Anything else goes as type 0, so the encoder never loses a frame's content.
- Sizes on the M7 at -Os: code 4.4 kB (rs 1420 B, il2p 2876 B, pktrx 116 B), measured on cabb79e5; 8cd14199 adds 28 B to il2p (2854 to 2882 B, both built here with `-mcpu=cortex-m7 -mthumb -Os`). RAM: 767 B of field tables, 135 B for the two codes, and 1084 B for each `pk_rx` (HDLC and IL2P together; host `sizeof`). No heap.

## Tests (`make run-il2p`, `firmware/test/test_il2p.c`, about 25 s)
On 8cd14199: test_il2p 1081 checks, 0 failed (1071 on cabb79e5). Nothing else was run: no full suite, no firmware build. The fork is untouched.
- The draft has no test vectors. These checks are worked from its text instead:
  - field multiplication against a separate carry-less multiply;
  - codewords zero at each root 2^(fcr+j);
  - a hand-worked type 1 header for APRS / N0CALL-9 "hi";
  - the draft's block-size formulas;
  - its claim that 1 bit wrong before descrambling gives 3 bits wrong after;
  - the scrambler drawing read as the recurrence y[k] = x[k] ^ y[k-4] ^ y[k-9].
- FEC level bit: both header types go out with it set (the hand-worked header's byte 0 is now 0xE1). A type 1 header with it cleared and new parity is refused by `il2p_decode`, and in a stream it counts once in `low_fec` (not `bad_header` or `bad_payload`) while the frame right after it comes out whole. The first run of the change caught type 1 headers losing the bit (the hand-worked header and the type 1 round trips failed); fixed before the commit. These checks were not run on a9cfbda2.
- Round trips: UI frames of 0 to 256 info bytes (one and two blocks), with and without digipeaters, and the largest frame (328 bytes). Also every I, S and U kind in the draft's tables, plus the ones type 1 can't carry (SABME, PID 0x20, lower-case calls, v1 C bits).
- Errors: 1 bad byte in the header and 8 in each block were corrected in all 600 trials. 9 to 12 bad bytes in one block were refused in all trials, with no wrong frame. With 2 bad bytes in the header (past its 1-byte limit), 599 of 600 were refused and none gave a wrong frame. Of 2,000,000 random headers, none was taken as a frame.
- One stream with AX.25, IL2P type 1, IL2P type 0 sent back to back, then AX.25 again: all 4 came out, both plain and inverted, and with 1 sync bit wrong. The AX.25 frames came out exactly as the deframer alone gives them. `pk_tx_build(PK_TX_AX25)` matches `hdlc_tx_build` bit for bit.
- Through the modem at 48 kHz (`afsk_mod`, white noise, `afsk_demod`), the same 64-byte frame 40 times. Frames decoded, AX.25 / IL2P:

| SNR in 3 kHz | 8 dB | 6 dB | 4 dB | 2 dB |
|---|---|---|---|---|
| 1200 Bd | 29 / 40 | 0 / 32 | 0 / 0 | 0 / 0 |
| 300 Bd | 40 / 40 | 40 / 40 | 39 / 40 | 17 / 38 |

## What the draft leaves open, and what this code does
1. The order of the larger and smaller payload blocks isn't given. This code sends the larger blocks first. Settled by Aram on #170 (Dire Wolf 1.8.1, a9cfbda2): our receiver took all 10 of Dire Wolf's frames at 1200 and 300 Bd, normal and inverted, two-block frames of unequal size included, with no bytes corrected.
2. "Zero as its first root" is read as 2^0, and the primitive element 2 is assumed (the draft doesn't name it).
3. The trailing CRC is "Hamming-encoded", but the draft gives neither the CRC nor the Hamming code. None is sent, and one that arrives is skipped.
4. Byte 0 bit 7 is reserved in the draft, which removed the lower ("baseline") FEC level in v0.6 without giving its parity counts. Dire Wolf reads it as the FEC level: with our 0 it took 1 of our 10 frames, and that one wrong; with the bit set to 1 in a copy, all 10 at both speeds (Aram, #170). It is now sent as 1 (`HDR_MAX_FEC`). A header with it 0 is refused before any payload is collected and counted in `low_fec`: neither the draft nor Aram's comment gives a rule for the lower level's parity counts, so it isn't decoded. Other bits in a type 0 header than the count are still ignored.
5. IL2P PID 2 ("yy10yyyy or yy01yyyy") can't give back one AX.25 PID. Those frames go as type 0, and a received PID 2 becomes 0x20.
6. The S-frame control map has no P/F bit. An S frame with P/F set goes as type 0, and a received S frame with bit 6 set is refused.
7. A type 1 header is only taken with callsigns of A-Z and 0-9, padded with spaces. This also catches some headers the 2 parity bytes miscorrect.
8. The packet table gives payload and parity as 0-1081 bytes. The 10-bit count allows 1023 bytes in 5 blocks, which is 1103. This build carries up to 328 bytes (the largest frame the HDLC path takes) and refuses a larger count.
9. Modulo-128 frames can't be told apart from a single frame. Type 1 assumes modulo 8, which covers APRS and the usual connected mode.

## Limits found
- While the receiver collects a header after a false sync (120 bits), it isn't watching for a real sync. A packet that starts in that window is lost. Within the 1-bit tolerance, false syncs on noise at 1200 Bd are about 1200 x 3600 x 50 / 2^24, or about 13 an hour, so this rarely matters.
- Without the CRC, a miscorrected header that still passes every check would give a wrong frame. None was seen in the trials above.
- The callback doesn't say which framing a frame arrived in. The radio's display or KISS would need that added.

## Left for later jobs
- Fork glue: the APRS glue builds an `hdlc_rx` on the demodulator's bits. It would build a `pk_rx` instead, call `pk_rx_bit`, and use `pk_tx_build` for TX.
- Setting: Packet › TX framing, AX.25 (default) or IL2P, held by the packet settings and passed to `pk_tx_build`. Receive always takes both, so it needs no setting.
- KISS: no change for frames. Optional later: a SetHardware command to choose the TX framing.
- Web app: the setting line, and a count of frames by framing once the callback reports it.
- Transmit interop after 8cd14199: owed to Aram's re-run against Dire Wolf (`gen_packets`/`atest`, as in his #170 review). No NinoTNC results yet.
- FX.25: a tag search on the same data bits in `pk_rx_bit`, sharing `rs.c` (its own first root). A frame it fixes has to be dropped when HDLC also passed it.

No dependencies added. No device steps.

Next: Aram re-runs transmit against Dire Wolf on 8cd14199; the coordinator reviews and merges the draft pull request; then the fork glue job.
