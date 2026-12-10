# exp-decode: sitting 1's expander caches decoded, ours against the stock (10 Dec 2026)

Readings (local, never committed): `$JOB/tmp/s1/logs/`, R-ours-213115 and R-stock-215534 (receive), Q-ours-213208 to -214115, Q-stock-215632 to -215847, L05-L11 ours, L05-L09 stock; 40 m FM by CAT (ours' L05 log: 7170000 Hz). Keyed = the poll block's txf (ours `txc_keyed`, the stock ts+0xaf: `s1lib.py`). Decoder `$JOB/tmp/xd-work/expdec.py`, its test `test_expdec.py` (3 tests on made-up words of each layout: OK), its output `xd-all.txt`.

## 1. Layouts (static)
- **Stock V3.7.2**: object n at `0x24000b20` + 4n (stock-377-4 § 3; `0x0806cd60` writes exp 0, then +0x1c exp 7). Byte +0 the bus address (`0x0805ebe4`: `ldrb r1, [r0]` at `0x0805ec00`, passed to `0x0806d9c4`); half-word +2 the value (getter `0x0805ec14`: `ldrh r0, [r0, #2]`; `strh` at `0x0805ec0a` only when that call returns 0). Bit writer `0x0805ecec` → `0x0805ec18`. So a word is value << 16 | address. The read addresses 0x4c 0x4a 0x44 0x46 0x48 0x40 0x42 0x4e are the 7-bit 0x26 0x25 0x22 0x23 0x24 0x20 0x21 0x27 of `hardware-reference.md` for 0-7, shifted (the shift: inference). `0x0806cfc4` loads exp 2 as `0x24000b28` (`0x0806d106`, `0x0806d10e`, `0x0806d12a`): object 2.
- **Ours test.9**: `pmr171_expanders`, 28 bytes (`gdb ptype /o`): `bus` @0, `uint16_t output[8]` @4, `started` @20, `fm_audio` @21, `fm_refused` @24; word 1 = output[0] | output[1] << 16, and so on. output[n] is the stock's object n (`firmware/expander/expander.c:11`-`:45`, address column).

## 2. Values, exp 0-7 (hex)
| State | Ours | Stock |
|---|---|---|
| Receive, 40 m, before any key-up | 4028 408e 1848 1c00 1280 4400 5ab4 08d0 (Q-213641) | 4028 408e 1848 1c03 1288 4400 5ab4 08d0 (Q-215632) |
| Keyed, steady (ours 62 blocks in 7 files, stock 56 in 8) | 402c 418e 1848 1c00 1280 0400 5ab5 88d0 | 4024 408e 1848 1c03 1288 4400 5ab5 88d0 |
| Receive after a key-up | 402c 418e 1840 1c00 1280 4400 5ab4 88d0 | 402c 408e 1840, then 1848 at the next row; 1c03 1288; exp 5-6 change in the blocks after unkey (5ab8, 7a1f, 5abf); 88d0 |

## 3. Bits that differ, steady keyed, 40 m
| Exp | Bit | Ours rx/keyed | Stock rx/keyed | Drives | In stock-377-4 § 2 |
|---|---|---|---|---|---|
| 5 | 14 | 1/0 | 1/1 | latch strobe of exp 6 bits 0-3 (tuner relays), high at rest (`hardware-reference.md:476`) | no |
| 1 | 8 | 0 before the first key-up, then 1/1 | 0/0 | not known (`:467`-`:468` list bits 2, 3, 7, 14); ours writes bits 8-10 = 1 on a CAT key-up (`txswitch.c:61`, `:173`-`:174`) and never clears them | no |
| 0 | 3 | 1/1 | 1/0 | set and cleared by `0x0806d21c` (`:464`); "speaker amp" (`expander.c:18`) | no |
| 4 | 3 | 0/0 | 1/1 | the 60 MHz-up band code (`:475`), not written below 60 MHz: the stock's 1 is left from an earlier frequency (inference) | no |
| 3 | 0, 1 | 0/0 | 1/1 | inputs (configuration 0x0003, `expander.c:29`): no pin effect (inference) | no |
- Exp 5 bit 14: ours holds it low for the whole key-up (`txswitch.c:163`; `expander.h:91`-`:92` cites "the stock's keyed HF reads"). V3.7.2 here: low in the one block before txf rose (L06-stock, blocks about 0.23 s apart) and in the unkey block, high in all 56 steady keyed blocks. This reading contradicts that basis for this firmware, band and mode. Effect on power: not known.
- Same keyed: exp 2 0x1848 (bit 3 = 1, bit 4 = 0), exp 3 bits 2, 3 = 0, exp 6 0x5ab5, exp 7 0x88d0 with exp 0 bit 2 = 1 (the `0x0806cd60(1)` pair), exp 4 bits 8, 15 = 0 on both (`expander.c:33`'s "high in TX" not seen on 40 m).
- Receive: ours clears exp 2 bit 3 at its first unkey (`txswitch.c:286`) and stays 0x1840 through later rows; the stock is 0x1848 again before each next key-up (after its frequency set: inference). Ours raises exp 0 bit 2, exp 7 bit 15 and exp 1 bit 8 at its first key-up and keeps them; the stock keeps the first two too.

## 4. Item 3
- Exp 3 bit 3, V3.7.2 keyed on 40 m: 0 in all 56 steady keyed blocks and every stock read. So no c = 3 write was left standing: the c = 3 call didn't run, or its exp 3 write was skipped by its skip-on-equal cache, or `0x080462a0` cleared it before the first keyed block (`hardware-reference.md:472`). Which call is the TX one: not settled. The xref of `0x24000b2c` doesn't list `0x0806cfc4`: how V3.7.2's routine reaches exp 3 is not read.
- Exp 2 bits 3 and 4 on the HF key-up: match, 1 and 0 on both (ours' bit 3 from `txsw_exp2_stock` > 0, `txswitch.c:170`-`:171`).
- Id 63 and A: in neither the R files (R-stock: swrm, I/Q, DMA, SAI, DAC, GPIO, expanders, ts+0x128, +0xaf, +0x297) nor V-stock. V3.7.2's `0x0806d102`-`0x0806d13c` (after `0x0804fcf8`) sets exp 2 bit 1 with bit 3 or 4: branch X's write. Bit 1 is 0 in every stock read, so no branch-X write was left standing (inference: no clearer of bit 1 seen). The default branch fits; V3 not ruled out.

## Left
- To settle: at a V3.7.2 40 m key-up, the frequency set's c (V3.7.2's equivalent of V3.7.7's `0x240185c0`), id 63 and A (V3.7.2 offsets not read); how `0x0806cfc4` writes exp 3.
- For a code job (no code changed): exp 5 bit 14 pulsed, not held, on key-up; exp 1 bits 8-10 on a CAT key-up and at unkey; exp 0 bit 3 keyed; exp 2 bit 3 in receive after unkey. Whether any bears on the HF power shortfall: not known; a keyed read with each one changed in turn would settle it.
- Out of date by this reading (comments, not changed): `expander.h:91`-`:92`, `txswitch.c:163`.
