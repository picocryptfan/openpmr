# cat-0x45-rxlo: 0x45 reads as an RX-LO / PLL band selector (static, inferred)

Code addresses here are running addresses of the V3.7.6 image, which is written at `0x08020000`. Before 23 Dec 2026 this report gave them 0x20000 lower (file offset + `0x08000000`); RAM addresses were right.

Static analysis of V3.7.6: read in the code, not checked on a radio.

Independent static RE of a stock PMR-171 image (UHSDR ForQ900-H7-V6-171,
**V3.7.6**), contributed from outside the project. It resolves the `0x45` meaning
that `docs/reports/cat-unknown.md` had as "not known what +0x23 selects (a
receive-LO setting)", and reads the `0x49` field writes again. Addresses are from
the V3.7.6 image, so they differ from the V3.7.2 backup in `cat-unknown.md`
(there the object is `0x2405d208`; here it is `0x2403e5ec`). Tool:
`arm-none-eabi-objdump` on the raw image.

## 0x45 - receive-LO / RX-PLL band selector (0-7, inferred)

Handler `0x0805905a`: it takes payload byte d0, clamps it to 0-7 (via the shared
clamp helper `0x0804DEB2`), stores the result as a byte at object `0x2403e5ec`
offset `+0x23`, then calls the apply routine `0x0806d2d8` on that object.

The apply `0x0806d2d8` reads as a frequency-band reprogram of the RX synthesiser:
- it walks a band table at `0x24000ca8` (24-byte rows) comparing `OBJ+4` (a
  frequency) against each row's value x `0xf4240` (= 1,000,000, i.e. MHz units),
  and copies the matched 24-byte row to the stack;
- it reads **`OBJ+0x23`** back (at `0x0806d3aa`) and ORs that 0-7 value into the
  synthesiser control word at **bit 14**, alongside other fixed and per-band bits;
- it then computes the PLL divider from the frequency with 64-bit math and an
  `88 MHz` reference constant (`0x0806d610`).

So `0x45`'s 0-7 value lands in three bits of the RX synthesiser/PLL control
word, applied at once against the current frequency's band row. From that bit-14
placement it is **inferred** to be a receive-LO / band-path selector. The handler
and the apply touch only the synthesiser object, so it does not read as an AGC
or a display-mode control. This agrees with `cat-unknown.md`'s "receive-LO
setting" reading (medium there); a radio check would settle it.

## 0x49 - the FHSS extra bytes (written, never read: read in the code, V3.7.6)

Handler `0x08059078` (V3.7.6): d0 -> enable routine `0x08056930`; `(d1<<8)|d2`
clamped 1-1000 -> block+2 (hop count); then it stores a boolean derived from
`d3 != 0` at block `+0x11`, and the raw `d4` byte at block `+0x12`.

So `+0x11` is a boolean taken from `d3 != 0` and `+0x12` is the raw `d4` byte -
matching `cat-unknown.md`'s "d3 != 0 to +0x11; d4 to +0x12" on a second image.
Their readers, traced (V3.7.6, block `0x2400dd08` there; `0x2400dd04` in the image `cat-unknown.md` used): every code load of the block's address, followed one register level, and every aligned word in the image that points into the block. `+0x11` and `+0x12` have the two stores above and no load. The config table has no id for them (it has `+0` and `+2`, the FHSS on byte and the hop count). So in this image the two bytes 0x49 sets change nothing. The flag-and-byte pattern would fit the FHSS screen's encryption and key, but that screen touches only `+0` and `+2` (`dmr-trace`), so the name is not shown.

## Cross-references
- `docs/reports/cat-unknown.md` 0x45 and 0x49 rows (meaning columns updated).
