# vu-exp2: the stock's exp 2 bits on every key-up, and TUNE's and the paddle's source (10 Dec 2026)
Brief `docs/briefs/vu-exp2.md`. Main `fee233dd`, fork `46b80c9d`. No device, no key-up, no flash. V3.7.7's `0x0806e09c`-`0x0806e270` and `0x08050298` read with objdump at `0x08020000` (listing in scratch, deleted); V3.7.2 not read again: stock-377-4 § 2 calls the two the same code, so this follows V3.7.7.

## 1. Exp 2 by branch (V3.7.7 `0x0806e09c`; MHz = hz × `0x431bde83` >> 50, `0x0806e0b4`-`0x0806e0ba`)
- **Default** (id 63 not 3, not X): MHz <= 174 bit 3 on, 4 off (`0x0806e0e0`-`0x0806e0f6`); above, bit 3 off, 4 on (`0x0806e146`-`0x0806e158`). Bits 1, 2 not written. Written on every call (no cache).
- **V3** (id 63 3, `0x0806e0dc`): code by whole MHz, below 71 0 (`0x0806e142`), 71-134 10 (`0x0806e15e`), 135-174 9 (`0x0806e162`), 175-299 5 (`0x0806e166`), 300 up 6 (`0x0806e16a`); code bits 3-0 to exp 2 bits 2, 1, 4, 3 in that order (`0x0806e18c`-`0x0806e1ba`), only when the code differs from cache `0x24000dba`.
- **X** (id 63 <= 2, A (ts+0x5cb) <= 1, `0x0806e0a4`-`0x0806e0b0`): `0x08050298` is band index 13, or 13-15 when ts+0x5b9 is 0 or 4 (`0x080502a4`-`0x080502c8`). True: bit 1 on, bit 3 = r4 = 0, bit 4 on (`0x0806e1d6`, `0x0806e1fe`-`0x0806e210`); false: bit 1 on, bit 3 on, bit 4 off (`0x0806e1e2`-`0x0806e1f4`); only when !true differs from cache `0x24000dba`. Bit 2 not written.
- **Unkey** `0x0806e248`: PA9 low, exp 2 bits 3 and 4 low; it doesn't touch cache `0x24000dba` (whole routine read).
- Not modelled: the cache. Ours writes the bits at every key-up. From the listing, a V3 or X radio keyed twice at the same code would keep bits 3, 4 low after the first unkey; whether anything else resets `0x24000dba` was not searched. Only matters for id 63 3 or X radios.

## 2. What changed
- `txsw_exp2_stock(model, a, hz, index, region)` (`txswitch.c:138`): returns `TXSW_EXP2(written, high)` (masks of bits 1-4, `txswitch.h:121`) per branch above; -1 outside id 63 0-8, A 1-3, or X at index 14-15 with the region not known (`TXSW_REGION_NONE`).
- `txsw_key_path_x` (`txswitch.c:208`): writes the code after the pin on every band, in the stock's order; row field `exp2_stock` (`txswitch.h:50`, PMR-171 row 1, `txswitch.c:61`) replaces `exp2_key`. `txsw_key_path` gives the default branch (`:185`). Unkey unchanged (bits 3, 4 low).
- Fork `pmr171_txswitch_glue.c:40` `exp2_code`: every band, with `Pmr171EepromCal_BandIndex(hz)` (the stock's band index; V3.7.7's `0x08045dc8`/`0x08045f84` not read) and region not known: ours has no ts+0x5b9.
- V/UHF still refused: `PMR171_VU_CONFIRM` 0 unchanged; no DAC, drive, pin, TX range, TX lock or protection change.

## 3. Exp 3 bit 3: not changed. Neither stock-377-4 § 2 ("which call is the TX one: not read") nor exp-decode § 4 ("not settled") settles which frequency set call is the TX one.

## 4. TUNE and the paddle
- `txsw_source_last` (`txswitch.c:349`), `TXSW_BY_PADDLE`, `TXSW_BY_TUNE` (`txswitch.h:104`): they take the last key-up's source & 3 (exp 1 bits 8-10 as it left them; 2 writes none); every other key-up stores its own. Before any key-up: the mic's 1 (`TXSW_SRC_FIRST`, `:111`), the stock's only line writer of ts+0x1c (`0x08095294`); its start-up value is not read.
- Fork: glue `last_src` (`:48`, `:91`); `RadioManagement_Request_TxOnPaddle` (`radio_management.c:2067`); tune passes `TXSW_BY_TUNE` (`:1587`); the pttpin glue's dah and dit lines (`pmr171_pttpin_glue.c:91`) and main's dit paths (`uhsdr_main.c:119`, `:152`) are the paddle. Left as the mic: main's shared PTT/dah line (`uhsdr_main.c:107`, `:134`), which can't tell the two apart.

## 5. Tests (all on `fee233dd`)
- test_txswitch: a 37-row table of `txsw_exp2_stock` (default by HF group, 6 m, 4 m, 2 m, 174/175 MHz, 70 cm and three id/A pairs; V3 at each edge; X by index and region; ranges), the key path's exp 2 ops per branch, a row without it; 8 source checks. test_txswitch_fill: 6 V/UHF key-ups (default, V3, X on 2 m and 70 cm) with the exp 2 ops in order.
- Changed expectations, each +1 op, exp 2 bit 4 low (`0x0806e0f0`-`0x0806e0f6`), or +2 on V/UHF (bits 3, 4, `0x0806e0e0`-`0x0806e0f6`, `0x0806e146`-`0x0806e158`): test_txswitch's path table, "HF key steps", "step 6", "HF, CAT or link", "a row with it" (both), V/UHF source 0 and 2, "keyed at 14.2 MHz", "PB1 seventh", "CAT, link or tune with the PTT held", "the mic's PTT"; test_txswitch_fill's "HF steps 4-6", "the mic's line", "VHF/UHF steps 4-6", the per-mode loop, "VHF/UHF in CW". test_keyup_ops re-recorded: a script checked the 22 HF lists are the old ones with `{3,2,4,1,0}` after `{3,2,3,1,1}` and the 4 V/UHF lists unchanged; hash 0x89796fb1 to 0x9dfa5581 (the bit-4-not-written mutant gives 0x89796fb1 back).
- 18 mutants, each caught by test_txswitch (and others): default above 174, bit 4 not written, V3 codes 10, 9, 5, 6, V3 branch out, V3 order, X index 13, X region not known, X region 0/4, X true, X branch out, the key path's exp 2 write, row gate off, source store out, PADDLE/TUNE out, first source 0.

## 6. Checks
Build running.

## 7. Keyed reads the V/UHF sitting needs (test radio: default branch)
- Stock V3.7.7 keyed 2 m then 70 cm: `mdw 0x24000b24 8` (exp 2 at `0x24000b2c`): bit 3 on, bit 4 off on 2 m; bit 3 off, bit 4 on on 70 cm; bits 1, 2 as before the key-up. Then ours, the same rows, with `PMR171_VU_CONFIRM` set only for that sitting by the coordinator.
- Id 63 (ts+0x59e) and A (ts+0x5cb) on the test radio, to confirm it takes the default branch; and a second key-up at the same frequency on any V3 or X radio for the cache.
