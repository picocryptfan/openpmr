# fx25-rx: FX.25 receive (receive only)

Brief: fx25-rx (19 Dec 2026). Branch `fx25-rx`, from `il2p` at 40aa0bdb; draft pull request against `il2p`. No radio, no TX, no setting.

## Sources
- The Stensat FX.25 specification could not be fetched: the stensat.org copy and its web archive copy gave no response, and the path tried in the Dire Wolf repository (`doc/FX-25.pdf`) gave 404.
- So every value comes from Dire Wolf 1.8.1's published source (wb2osz/direwolf, tag 1.8.1). No code was copied:
  - `src/fx25_init.c` 76-78: RS over GF(2^8), field polynomial 0x11D, first root 1, primitive element 1, with 16, 32 or 64 parity bytes.
  - `src/fx25_init.c` 100-119: the 64-bit tag values and the block sizes. Tags 1 to 11 are used; 0 and 12 to 15 are reserved or undefined.
  - `src/fx25_init.c` 120: a tag is taken with up to 8 bits wrong.
  - `src/fx25_rec.c` 170-226 and `src/fx25_send.c` 199-225: the bit order. The tag goes low byte first, then the data, then the parity, every byte least significant bit first. These are the data bits after NRZI (`src/hdlc_rec.c` 497-506).
  - The unsent bytes of a short block count as zeros between the data and the parity (`fx25_send.c` 166, `fx25_rec.c` 202-214).
  - `src/fx25_send.c` 295-334: the data part is a flag, the stuffed frame and its FCS, a flag, then flag bits to the end.

## Done (commit ace5022e)
- `firmware/packet/fx25.c`, `fx25.h`: the receiver.
  - The tag search takes Dire Wolf's limit of 8 bits wrong. Any two tags differ in 32 bits (the test checks this), so 8 can't confuse two tags. In random bits, a given tag matches with a chance of 2.8e-10 per bit.
  - It reads the block and corrects it with `rs.h` (first root 1). A correction that lands in the unsent zero bytes is refused.
  - It then finds the first HDLC frame: flags, bit stuffing, aborts and the FCS. The frame is unstuffed in place, so no second buffer is needed.
  - Counters: `tags`, `frames`, `fixed`, `bad_rs`, `no_frame` and `bad_fcs`. A frame that fails its FCS after correction is dropped and counted in `bad_fcs`.
- `firmware/packet/pktrx.c`, `pktrx.h`: FX.25 takes the same data bits as the HDLC deframer.
  - If the deframer passed a frame while an FX.25 block was coming in, and the FX.25 frame is the same byte for byte, the FX.25 frame is not passed again; `fx25_dups` counts these.
  - The deframer always sees the closing flag before the block's parity ends, so it always comes first.
  - When the block ends, the stored copy is cleared, so a repeated transmission is still passed.
- `firmware/test/test_fx25.c`, a new host test (`make run-fx25`). It checks:
  - Every tag's block size: the shortest frame, a middle one and the longest that fits, through `pk_rx` and through the FX.25 receiver alone.
  - Each tag with 1 up to its correctable number of bad bytes, the first one inside the frame so the deframer misses it, and 0 to 8 tag bits wrong: one right frame each time, with the corrected byte count right.
  - One bad byte past the correctable number: refused every time, never a wrong frame.
  - A tag with 9 bits wrong is not taken.
  - A tag followed by random bits (3000 runs) gives no frame, and every block is refused. 4e6 random bits matched no tag.
  - Plain AX.25 still decodes, with FX.25 untouched. Two blocks in a row, including the same frame twice, are each passed once.
- The test encoder is written from the same Dire Wolf source as the decoder, so a misreading the two share would not show. The next check is Aram's Dire Wolf `gen_packets -X` files, one per tag.

- `test_fx25`: 255 checks, 0 failed. `test_il2p`: 1081 checks, 0 failed. Both were built from the tree committed as ace5022e. Their outputs on the final commit are in the pull request.
## Sizes (arm-none-eabi-gcc -mcpu=cortex-m7 -mthumb -Os -std=c11, as il2p measured)
- Code: fx25 960 B (tag table included); pktrx went from 116 to 276 B; rs and il2p are unchanged (1444 and 2882 B).
- Static RAM: 202 B for the three codes (16, 32 and 64 parity bytes). Each `pk_rx` went from 1084 to 1624 B (host `sizeof`): the FX.25 receiver is 296 B, and the dedup copy is 235 B plus its length and counter. No heap.
- Stack (`-fstack-usage`), deepest path: `pk_rx_bit` 40, `fx25_rx_bit` 32, `fx25_block_decode` 24 and `rs_decode` 488, so 584 B. Any other function in rs.c uses at most 56 B more.

- `pktrx.c`, `il2p.c` and `fx25.c` are in no firmware image yet: no entry in `uhsdr/mchf-eclipse/Makefile`. The build results are in the pull request.
## Open points
1. While a block is being read, the tag search waits, as Dire Wolf's does. A false tag match from noise blocks the search for at most 2,040 bits.
2. Only the first frame in a block is taken. Dire Wolf also takes only one.

## Docs made out of date
- `docs/coverage.md` still lists FX.25 as planned, and `docs/reports/aprs-modem.md` describes it as future work. They are left for the coordinator.

## Next
- Build both firmware images (owed: a merge check held the build lock when this job ended), then Aram's Dire Wolf FX.25 files.
