# stock-377-3: stock-377-2's leftovers (10 Dec 2026)
Brief `docs/briefs/stock-377-3.md`. Static only: no device, SWD, serial port or build. Old: V3.7.2 (the SWD backup's app); new: V3.7.7 (`FW-NEW.bin`, SHA-256 f5886b47fd371b2e...), both at `0x08020000` through `tools/stock-ana.sh`; listings, normalised diffs and two extractors in scratch, deleted at the end. Addresses old → new. "Same" = the same instructions once addresses, moved fields and block order are set aside. No unit values. Inferences are marked.

## 1. The boot dispatcher: a start saves only after a person answers a dialog that shows while setting id 40 is 0 (high)
- `0x08056378` → `0x08056844` (V3.7.7's boot routine `0x08056ad0` calls it at `0x08056adc`): setup-trace's second code pad. Same in both: a sorted, address-free comparison differs only in moved fields (+0x5b5 → +0x5b1, +0x1e1 → +0x1dd, +0x5b8 → +0x5b4) and jump-table words.
- First test, the byte ts+0x5b1 (`0x0805684a`): setting id 40, 0-1, default 0, in both (descriptors `0x080e7e4c` → `0x0811c060`), settings-trace-4 § 3's stamp flag, menu item 95 (its RESET clears it), loaded from the serial EEPROM at start.
- Flag set (a normal start, `0x08056a7c`-`0x08056aa2`): the chip's unique ID word 0 (`0x0806e964` → `0x0806e948`, base `0x1ff1e800`) goes to ts+0x5b4 (id 428, `0x0811c690`) in RAM if it differs; a 16-bit read of the SPI NOR (`0x0806d9be`, byte 2 x 0x1ac + 1, command 3 at `0x0806d7d2`), result unused. No save, no write.
- Flag clear: a two-choice dialog and a key loop (`0x0805689e`-`0x080568cc`). The code choice takes digits (key codes 19-28) into the code check `0x080504c8`; agent or factory sets ts+0x5b or +0x5a and returns, no save. The other choice (`0x0805694a`-`0x08056996`): ID word 0 → ts+0x5b4; a fixed 16-bit value to that NOR slot (`0x0806da0c`, only if it differs, through `0x0806d914`: reads the slot's 4 KB sector, programs when blank, else `0x0806d986`, not read, an erase and rewrite by its shape: inference); the RTC date (`0x080291b0`, binary) into the user block +0x1b0-+0x1b2 as year, month, day (settings-trace-4's untraced second date); id 40 = 1; **ts+0x1dd bit 0 set, UHSDR's Transmit Disable** (settings-trace-4 § 1, stock-377-2 § 3); then the settings save `0x08051604` → `0x0804aa00` → the 0x498-byte EEPROM write-back `0x0806f2d4`.
- The boot routine's 19 other callees reach no save, no write-back, no MCU flash program (`0x0806d464`) and no NOR write (`0x0806d914`) (`stock-ana.sh reach`, direct calls only). The graph's path dispatcher → `0x0806da0c` → `0x0806d588` is an artefact: `0x0806da0c` ends at `0x0806da36`; `0x0806da38` is a separate wrapper of the sector-14 save.
- For a tester: with id 40 at 1 no start saves; values reach the chip only at a later save (stock-377-2 § 1), and then the whole RAM copy goes back, any range-reset id included (item 4, not read). With id 40 at 0 the dialog shows at start; its non-code choice saves and switches TX off, which the person must switch back on (the TX-EN row).

## 2. Frequency set with TX (`0x08046fd4` → `0x08047670`): same as V3.7.2 bar the FM edge; ours matches V3.7.7 (high)
- The "5 → 3" of stock-377-2 § 3 are not code: they are the high halves of literal-pool RAM words, 0x2405xxxx → 0x2403xxxx (the moved RAM; e.g. `0x08047820`-`0x08047830`). The other differences: the edge (0x0103663f with `bls` → 0x01ab3f00 with `blo`: 17 → 28 MHz), and V3.7.2's two identical `r0 = 1` arms before `0x0805ef10` → `0x0805f078` merged into one (`0x080479e6`).
- BK4819 register 0x50, same in both: 0xBB20 (`0x0805f4ce` → `0x0805f61e`, called at `0x08047136` → `0x080477d4`) below the edge, 0x3B20 (bit 15 clear; `0x0805f4dc` → `0x0805f62c`, at `0x08047160` → `0x080477fe`) at or above it on the direct path. Ours: `firmware/txcarrier/txcarrier.c:211` (0xBB20), `:215` (0x3B20), edge 28 MHz (`txcarrier.h:5`): as V3.7.7. Meaning: 0xBB20 is the audio path muted (`txcarrier.h:9`, tx-carrier); bit 15's own meaning: not known.

## 3. V/UHF bit setters, V3.7.7 against ours (partial; conditions not all read)
| # | V3.7.7 (address) | Ours (file:line) | Settles |
|---|---|---|---|
| 1 | Expander objects at `0x24000b24` + 4n (exp 2 = `0x24000b2c`, exp 7 = `0x24000b40`): inference, from exp 2 bits 3/4 and exp 0 bit 2/exp 7 bit 15 landing there; V3.7.2's are at `0x24000b20` (`tools/rfswitch/rfswitch.py:178`, `tools/swd/test_run.py:118`) | n/a | on V3.7.7, read 9 words from `0x24000b20`: the first must not be an expander object |
| 2 | PB1 high at key-up only when `0x0804f3d0` returns 0 (`0x0806e276`-`0x0806e282`); V/UHF test by its role: inference | `txswitch.c:164` (HF only, `key[b]`) | 2 m key-up: GPIOB ODR bit 1 low |
| 3 | PA9 high (`0x0806e238`, GPIOA BSRR 0x200) called at `0x0806e290` after `0x08050298`, behind a test at `0x0806e28a`-`0x0806e28e` not read | `txswitch.c:164`, V/UHF only (`:60`, `hf_vu_pin` 0) | read those bytes; keyed 2 m and 20 m: GPIOA ODR bit 9 |
| 4 | Exp 2 bits 3/4: 1/0 (`0x0806e0ec`, `0x0806e1ea`), 0/1 (`0x0806e14e`), r4/1 (`0x0806e206`, stock-377-2 § 3); exp 2 bit 1 = 1 (`0x0806e1dc`); conditions not read | HF: bit 3 when `txsw_exp2_stock` > 0 (`:170`-`:171`); V/UHF: none (`exp2_key` NONE, `:62`) | the branches before each; keyed 2 m: exp 2 on both firmwares |
| 5 | Exp 2 bits 1-4 and exp 3 bits 2-3 with computed values (`0x0806e176`-`0x0806e1ba`): meaning not read | none | the same read |
| 6 | Unkey `0x0806e248`: PA9 low, exp 2 bits 3 and 4 low; PB1 low at `0x0806e296` | `:284`-`:287` | same: none |
| 7 | Frequency set's writer `0x0806cd60` → `0x0806de3c`: exp 0 bit 2, exp 7 bit 15 (five writes, `0x0806de50`-`0x0806de84`); per-argument values not compared | `txcarrier.h:11`, `:16` (from V3.7.2) | compare the two branches |
| 8 | Keying routine calls `0x0806e2a8` (`0x08047f7a`): reads PC2 and PG10, writes nothing | none | none |

## 4. Ranked for HF power and V/UHF drive
1. Rows 4-5 (exp 2 on a V/UHF key-up): ours sets no exp 2 bit there; V3.7.7 has four setters whose conditions are unread. Settles: the static read of `0x0806e0c0`-`0x0806e1c4`, then exp 2 keyed on 2 m.
2. Row 3 (PA9's test) and row 2 (PB1's): ours keys one pin per band; if V3.7.7's PA9 test passes on HF it would raise PA9 there too. Settles: the bytes at `0x0806e284`-`0x0806e290`.
3. Row 1: any sitting reading V3.7.7's expander caches with the V3.7.2 base reads the wrong objects.
4. Item 1's TX Disable: a tester on stock with id 40 at 0 who takes the non-code choice keys with no RF (stock-sitting § 1).

## Left
Not read (budget): item 3's conditions (rows 2-5, 7; and which address the keying routine uses to reach `0x0806e274`); item 4 whole: V3.7.2's menu call of the TX/RX switch (`0x08040260`/`0x0804027a`), "Mic/Line Select"'s byte, readers and ours, the stock loader's range rule. Next: those reads, in that order. Docs out of date: stock-377-2 § 3 (the 5 → 3), setup-trace (second pad: reached from the boot routine), settings-trace-4 § 3 (the second date's writer), `tools/rfswitch` default under V3.7.7 (inference).
