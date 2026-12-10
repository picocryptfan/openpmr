# stock-377-4: the V/UHF and PA9 setters, and stock-377-3's item 4 (10 Dec 2026)
Brief `docs/briefs/stock-377-4.md`. Static only: no device, SWD, serial port or build. V3.7.7 (`FW-NEW.bin`, SHA-256 f5886b47fd371b2e...) and V3.7.2 (the SWD backup's app), both at `0x08020000` through `tools/stock-ana.sh`; listings in scratch, deleted at the end. Addresses are V3.7.7's unless marked V3.7.2. No unit values. Inferences are marked.

## 1. PA9 on an HF key-up: V3.7.7 never raises it (high)
- Band switch `0x0806e274(1)`: `0x0804f3d0` returns 0 → PB1 high (`0x0806e27e`-`0x0806e282`); else PA9 high through `0x0806e290` → `0x0806e238`. The bytes at `0x0806e284`-`0x0806e28e` are not a test: `0x0806e284` ends the PB1 arm, and `0x0806e286`-`0x0806e28e` put `!0x08050298()` in r0, which `0x0806e238` never reads (`0x0806e238`-`0x0806e240`: GPIOA, 0x200 to BSRR, return). PA9 goes high exactly when `0x0804f3d0` is nonzero.
- `0x0804f3d0`: the band index of a stored frequency (`0x08045dc8` → `0x08045f84`) in 12-13 when the region byte ts+0x5b9 is not 0 or 4, in 11-15 when it is. It reads no mode, key source or PTT flag. It is V3.7.2's `0x0804ee70` with the field moved (+0x5bd → +0x5b9), the logic ours copies (`firmware/txswitch/txswitch.c:64`-`:80`). `0x08045f84` is V3.7.2's `0x0804591c` instruction for instruction, and the 85 band-entry pointers behind V3.7.2's `0x08131a20` resolve to the same (start, size) values as a pointer table at V3.7.7 `0x0816ca08` (scripted compare). That V3.7.7's start-up loads that table: no direct literal for it, not confirmed.
- The only other bit-9 BSRR set in V3.7.7, `0x0806e050` (`0x0806e044`), is on GPIOB (PB9). The band switch and its two helpers match V3.7.2's `0x0806d1a0` (normalised diff: moved fields only).
- Callers with r0 = 1: `0x08047ccc` in the TX/RX switch `0x08047a80` (keying routine `0x08047e04` → `0x08047a80` → `0x0806e274`, `stock-ana.sh path`), taken at `0x08047c9e` when byte `0x24034d6c`+0x644 is not 1; and `0x08074334` in `0x08074324`, only when that byte is nonzero and its argument changes. What the byte is: not known. Unkey (r0 = 0): `0x08047070`, `0x08047d6e`, `0x08074350`.
- So test.10's ours (`hf_vu_pin` 0, `txswitch.c:60`; PB1 to 73.999999 MHz, PA9 118-225 and 300-520) matches V3.7.7 for every key source and mode. Settles it on the radio: keyed 20 m on V3.7.7, GPIOA ODR bit 9 low.

## 2. Key-up by case: V3.7.7 against ours
`0x0806e09c(c, hz)` runs in the frequency set `0x08047670` (c = 3 at `0x08047734` when byte `0x240185c0` is 0, `0x080476be`; c = 4 at `0x0804799e`), reached from the keying routine (`0x08047e04` → `0x08047a80` → `0x08047670`). Which call is the TX one: not read (ours' `firmware/rfpath/rfpath.h:42` says 3). Its branches, by id 63 (ts+0x59e) and A (ts+0x5cb): **default** (id 63 not 3 and not (id 63 <= 2 and A <= 1)), **V3** (id 63 = 3), **X** (id 63 <= 2 and A <= 1). Same code as V3.7.2's `0x0806cfc4` (normalised diff: moved fields, registers, one operand below). The bit writer `0x0805ee54` → `0x0805ed80` sets the bit when the value is nonzero.

| Key-up | Pin | Exp 2, default branch | Exp 3 | Ours (file:line) |
|---|---|---|---|---|
| HF to 30 MHz | PB1 | bit 3 = 1, bit 4 = 0 (`0x0806e0e4`-`0x0806e0f6`) | bit 2 = 0; bit 3 = (c == 3) | PB1 (`txswitch.c:164`); exp 2 bit 3 when `txsw_exp2_stock` > 0 (`:170`-`:171`, `:140`-`:149`); exp 3 bit 2 by frequency (`rfpath.c:118`-`:119`), bit 3 never |
| 6 m, 4 m | PB1 | as HF | bit 2 when hz > 74 MHz (A > 1, `0x0806e0cc`) or >= 70 MHz (A <= 1, `0x0806e112`) | as HF; both edges at `rfpath.c:118` |
| 2 m | PA9 | bit 3 = 1, bit 4 = 0 (MHz <= 174, `0x0806e0e0`) | bit 2 = 1; bit 3 = (c == 3) | PA9 (`txswitch.c:164`); **exp 2 none** (`exp2_key` NONE, `:62`); exp 3 bit 2 (`rfpath.c:119`), bit 3 never |
| 70 cm | PA9 | bit 3 = 0, bit 4 = 1 (`0x0806e146`-`0x0806e158`) | as 2 m | as 2 m: **exp 2 none** |
| Unkey | PB1, PA9 low | bits 3, 4 low (`0x0806e248`) | not written | `txswitch.c:284`-`:287` |
- Exp 3 (`0x0806e0fc`, `0x0806e16e`-`0x0806e188`; written only when it differs from cache `0x2403e6c8`): bit 3 = (c == 3), bit 2 = above the edge; not written in branch X. Ours matches bit 2 and the branch-X skip (`rfpath.c:115`-`:119`) but never sets bit 3: every caller passes flags 0 (`firmware/hop/hop.c:81`, `:202`; the fork's `pmr171_rfpath_glue.c:75`, `:87`, `:124`).
- Branch V3 (`0x0806e11e`-`0x0806e16c`, then `0x0806e18c`-`0x0806e1ba`): exp 2 bits 1-4 from a code by whole MHz: below 71 none; 71-134 bits 2, 4; 135-174 bits 2, 3; 175-299 bits 1, 3; 300 up bits 1, 4; written only when the code differs from cache `0x24000dba`. Ours: `txsw_exp2_stock` -1 from 71 MHz (`txswitch.c:146`-`:147`), now decodable.
- Branch X (`0x0806e1c4`-`0x0806e214`): `0x08050298` (index 13; 13-15 with region 0 or 4) false → bits 1, 3; true → bits 1, 4; only on a change of cache `0x24000dba`. At `0x0806e1fe` bit 3 gets r4, which is 0 there (`cbz` at `0x0806e1e0`): stock-377 § 3's "if r4 is nonzero" can't happen, and V3.7.7 equals V3.7.2's `movs r2, #0`. Ours: -1 (`txswitch.c:144`-`:145`), now decodable.
- Row 7: `0x0806de3c` = V3.7.2's `0x0806cd60` per argument: 0 → exp 0 bit 2 and exp 7 bit 15 low; 1 → both high; 2 → exp 7 bit 15 low. Ours: 1 at `firmware/txcarrier/txcarrier.c:247`-`:248`, 2 at `:252`; no write of exp 0 bit 2 low found in `firmware/txcarrier` or `firmware/txswitch` (the fork not searched).
- For the V/UHF sitting (inference: what these bits drive is not known): on a keyed 2 m, ours lacks exp 2 bit 3 and exp 3 bit 3; on 70 cm, exp 2 bit 4 and exp 3 bit 3. Settles: exp 2 (`0x24000b2c`) and exp 3 (`0x24000b30`) on V3.7.7 keyed 2 m against ours' same bits, one row at a time.

## 3. Row 1: V3.7.7's expander objects start at `0x24000b24` (high)
- Static: `0x0806de3c` writes exp 0 bit 2 at `0x24000b24` and exp 7 bit 15 at +0x1c (`0x24000b40`) where V3.7.2's `0x0806cd60` uses `0x24000b20` and `0x24000b3c`; `0x0806e09c` uses `0x24000b2c` (exp 2) and `0x24000b30` (exp 3): base + 4n.
- So on V3.7.7, `tools/rfswitch/rfswitch.py:178` (`--objects 0x24000b20:8`) and `tools/swd/test_run.py:118` (`mdw 0x24000b20 8`) read a word that is not an expander first, label exp n-1 as exp n and miss exp 7. `test_run.py:116`'s `0x2405d988` is a V3.7.2 ts address (ts moved to `0x2403e7a0`, stock-377). No code changed. Settles: on V3.7.7, `mdw 0x24000b24 8`.

## 4. Item 4
(in progress)

## 5. Docs out of date
(in progress)

## Left
Next: item 4 (V3.7.2's menu code `0x08040260` is a 254-case switch on the item id, `0x0804027a`-`0x08040280`), then item 5.
