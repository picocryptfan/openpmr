# tx-carrier: the stock's TX frequency set (step 8) on key-up, and its undo (9 Dec 2026)
Static decode of the SWD app image (`tools/stock-ana.sh`, listings kept outside the repository); main `tx-carrier`, fork `tx-carrier`. No device, SWD or key-up.

## Decoded: `0x08046fd4(1,f,1)`, main path (`0x2405e1ec[1]` 0, flag `0x24016f8c` 0)
- BK4819 frequency `0x08046d3c(f,1)`: dial; + `0x080454a8(1)` in CW (mode 2: ±`ts+0x120` or ±750 by `ts+0x1f4`/`+0x1f5`/`+0x142`); + TX IF `ts+0x4c` (setting, reset 45 MHz) unless FM (mode 5) above 16 999 999 Hz (literal `0x0103663F`) with `ts+0x1e6` bit 1 clear; + 20 x `ts+6` when `ts+0xba` is 1 (XIT). `ts` = `0x2405d3a0`.
- HF SSB/AM, FM below 17 MHz: `0x0804537c(1)` Si5351 TX (CLK2 = 4 x (IF + `0x08032fd4`), offset from `ts+0x1f8`, left out in CW and mode 6 with `ts+0x1a6` 1 or 2, `0x0804552c`); `0x0805f4ce` 0x50 0xBB20; `0x0805f580` 0x38/0x39 (x (1 + c/10^7), c = store +0x5dc, the unit's calibration); its transmit-on `0x0805f4ec`: PA `0x0805f2e8` 0x36 = 0xFF80|0x38 (skipped when unchanged), 0x37 0x1D0F, 0x52 0x028F, 0x30 0, 0x40 0, 0x43 0x0050, 150 ms, 0x30 0xC0FA; `0x0806cd60(1)`: exp 0 bit 2 = 1, exp 7 bit 15 = 1.
- FM from 17 MHz: no Si5351 write; 0x50 0x3B20 (`0x0805f4dc`); sub-tone `0x0805f790` (`ts+0x22c` 0: 0x51 0); 0x38/0x39 at the dial; transmit-on: 0x36 = 0xFF80 | clamp(store +0x2a8+band x +0x2e0 / 100, 0, 7) | 0x38 (or 0x10 by +0x5a2/+0x5bd), 0x40 0x34D0, 0x43 0x7F20, 0x43 `0x0805f454(2)`, 150 ms, 0x30 0xC1FE; `0x0806cd60(2)`: exp 7 bit 15 = 0.
- Then, both: filters `0x08046dd8(f)` and `0x0806cfc4(4,f)` (flag 0), `0x08034a28`, in TX `0x080349e0(store +0x2dc)`; exp 7 bit 10 = `e1ec[1]` when `e1ec[0]` set (`0x08047334`); exp 7 bits 11-12 the code (`0x080473ac`): FM from 17 MHz 3 (bits 1 1), else 1 (0 1), codes 1/2 swapped on variant A 2-3. The transmit-on and PA tests read `ts+0x50`, the previous (receive) tune; ours uses the dial.
- Unkey (`0x08046fd4(0,f,0)`): `0x0804537c(0)` Si5351 receive state, SPI4 tune, `0x0805f5e8` 0x37 0x1F0F, 0x30 0, 0x30 0xBFF1, exp 7 code. Nothing lowers exp 0 bit 2 or exp 7 bit 15.

## Built
- `firmware/txcarrier/txcarrier.c` (main 578c19fa): `txc_key` / `txc_unkey` write lists in that order, `txc_refused`. `bk4819_write_keyed` and `bk4819_tx_value_is_stock` (`firmware/bk4819/bk4819.c`): 0x30 0xC0FA/0xC1FE and 0x36 0xFFB8-0xFFBF/0xFF90-0xFF97 only with keyed set; `bk4819_write` still refuses all.
- Fork 661b11ce: `pmr171_txcarrier_glue.c` (Si5351 over `Pmr171Si5351_Write`, BK4819 over `Pmr171Bk_WriteKeyed`, expanders over `Pmr171TxSwitch_Other`); keyed = `Pmr171TxSwitch_HfKeyed` (steps 4-6 ran, HF path the switch allows). `radio_management.c`: unkey part 0 before and part 1 after `RadioManagement_ChangeFrequency`; key-up after it (after steps 4-7, before codec step 9); a failed step 8 unkeys as the switch's failure does (TXR_SWITCH_FAILED). `Pmr171TxSwitch_KeyUpRefused` adds `Pmr171TxCarrier_Refused` (TXPR_TX_NOT_KNOWN). Every unkey (PTT, links, timer, trips) goes through that RX branch: `UnkeyOps` has no other caller.
- Defaults chosen (ours has no counterpart): TX IF 45 MHz; Si5351 offset 0 (the stock with `ts+0x1f8` 0); BK4819 c = 0, uncalibrated: the carrier is off by the BK4819 reference's error (the stock's c range is ±150 ppm, 8.9 kHz at 59.2 MHz); PA write sent every key-up; flag `0x24016f8c` and `e1ec[0]` taken as 0 (exp 7 bit 10 not written).

## Refused as not known (key-up refused, reason shown), and the reads that settle it
CW (`ts+0x1f4`/`+0x1f5`/`+0x142` meaning); DIGI, SAM and other modes (mode 6's offset rule); FM from 17 MHz (store `0x24017014`+0x2a8..0x2b7, +0x2e0; the 0x43 word of `0x0805f454(2)`: static, `stock-ana.sh` on its table); a sub-tone there (tone word table); board variant not read. The defaults: SWD on the running stock of `0x2405d598` (+0x1f8), `0x24016f8c`, `0x2405e1ec`, store +0x5dc. Not decoded: `0x0806cfc4(4,f)` and `0x080349e0` in TX, the RX branch at `0x08047356` (variant A above 2).

## Tests (`firmware/test/test_txcarrier.c`, `test_bk4819.c`); each failed with its code removed
SSB 14.2 (and swapped code, AM), FM 14.2, FM 29.6 at 5 kHz deviation, FM 29.6 with made-up PA/bandwidth words, unkey, key-then-unkey register model, nine refusals listing nothing. Removed and failing: exp 0/7 bit 15 writes (10 fails), Si5351 ops (75), refusal check (9), unkey's receive-on (5), FM-from-17-MHz test (26), keyed flag in `bk4819_write_keyed` (12), its stock-value check (11). The fork's unkey paths have no host test of their own.

## Checks
Running (chain started 9 Dec on main 3d5621ae, fork 661b11ce).

## Next
- A dial move while keyed: not checked whether ours re-runs step 8 (the stock re-runs the frequency set). A BK4819 write skipped on a busy SPI2 (display drawing) fails the key-up (counted in `pmr171_txc_fails`).
