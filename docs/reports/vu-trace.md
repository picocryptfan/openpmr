# vu-trace: the stock's V/UHF power path, and whether its power setting reaches DAC1 (16 Dec 2026, static)

Brief: `docs/briefs/vu-trace.md`. Static only: the stock app through `tools/stock-ana.sh` (func, around, callers, listing; the listing kept outside the repository and deleted at the end). No radio, no builds, no code changed. Confidence per answer: read in code, inferred, or not found. ts = `0x2405d3a0`, store = `0x24017014` (the listing's literal values).

## Answer
On this radio (variant A `ts+0x5cf` = 2, hf-power.md), the stock's V/UHF power setting reaches neither DAC1 channel nor the BK4819 PA level. It reaches only the I/Q factor `ts+0x44`, as on HF (read in code). Whether that factor changes RF power on V/UHF FM is not known (the BK4819 modulates; nothing traced here shows how the codec output reaches it). Row 21 settles it.

## 1. The V/UHF branch of `0x08045978` (read in code)
- Entry: `0x08045a22` calls `0x0804ee70` (the V/UHF test); true goes to `0x08045a2c`, false to the HF branch `0x08045cd6`. The branch switches on variant A: 2 → `0x08045a9e`, 3 → `0x08045b9e`, 0 → `0x08045a44`, other → no V/UHF term.
- Variant 2, bands 14-15 (`0x08045aa8`): f = u16 store `+0x286+2i` / 100 x `ts+0x5d6` / 100, then x 0.3 (double at `0x08045c50`) unless the model id `ts+0x5a2` is at most 3 and the region `ts+0x5bd` is neither 0 nor 4.
- Variant 2, band 12 = 2 m (`0x08045b08`, `0x0804fce4` is "band index is 12"): f = `ts+0x5d0` / 100 x `ts+0x5d6` / 100. Other V/UHF bands, 70 cm included (`0x08045b56`): `ts+0x5d1` in place of `ts+0x5d0`. The model and region reads after both (`0x08045b38`-`0x08045b54`, `0x08045b80`-`0x08045b9c`) branch to the same place either way: no 0.3 on 2 m or 70 cm.
- Variant 3 (`0x08045b9e`): f = byte `0x24017418 + 20i + k` / 100 (k = setting - 1, from `0x08048dd8`, which also stores k at store `+0x2e2`), x 0.3 or 0.1 by model and region. On variant 3 the setting picks a table entry. Not this radio.
- Shared tail `0x08045d0c`, both branches: when variant A is 2 and `ts+0x142` and the VSWR scan flag `ts+0x5b0` are both 0, f is multiplied by S / 20 (store `+0x2df`, range 0, `ts+0x128` = 0) or S / 10 (store `+0x2de`, range 1); with model id 7 on range 0, by (S - 100) / 100 instead (`0x08045dee`; its use not known). Then a cap: over 0.55, `ts+0x44` = 0.55f (`0x08045d30`, literal `0x08045e70`). So on 2 m and 70 cm the setting scales the factor linearly, as on HF (read in code).
- `ts+0x142`: not identified in the stock (hf-power.md). Ours' comment at `firmware/txcarrier/txcarrier.c:97` ties it to TUNE (inferred, medium). When it is set, the S factor is skipped.

## 2. The drives on V/UHF (read in code)
- DAC1 ch1 (PA4), `0x08045590` → `0x0806cf28`: 2 m: 4 x (`ts+0x27` + (int8)(`ts+0x179` - 100)), with `ts+0x18b` on range 1; other V/UHF: 4 x (`ts+0x27` - 4 + (int8)(`ts+0x16d+k` - 100)), k = `ts+0xab`, `ts+0x17f+k` on range 1. 0 when negative, 250 above 250. One more case (`0x08045670`): model id at most 2, `ts+0x27` = 38 and a word at `0x24033ffc+8` within 1500-1700 scale it down. No read of `+0x2de`, `+0x2df` or `+0x2e2`. Correction: tx-power-b.md:27 puts the -4 on index 12; the code puts it off 2 m (`0x08045650`, on the not-band-12 path).
- DAC1 ch2 (PA5), `0x08045f54` V/UHF branch `0x08045f66`-`0x08045f82` → `0x0806cf58`: 2 x store `+0x2b9 + ts+0xab`, 250 above 250. No power read.
- BK4819 0x36, `0x0805f2e8`: 0xFF80 | clamp(store `+0x2a8+band` x store `+0x2e0` / 100, 0, 7) | 0x38, or 0x10 when the model id is over 3 or the region is 0 or 4; 0x38 alone when `0x08046d2c` is true or the dial is at or under 0x0103663f; no write when the mode `ts+0xb3` is 5 or the value equals the cache `0x24000b5c`.
- Store `+0x2e0` (`0x08048558`, called from `0x080468e2`): it reads S (`0x080485a8`/`0x080485e0`); on variant A at most 2 with `ts+0x142` and `ts+0x5b0` clear it writes 100 (`0x08048c8c`), so the 0x36 level is the band's own byte, whatever S. With either flag set and the mode not 2, 5 or 6, it writes S x 100 / 20 / 5 = S (`0x08048cd8`). Variant 3 and up writes 100 likewise (`0x0804863e`).
- Every reader of `+0x2df`/`+0x2de` in the listing (20) lies in `0x08045978`, `0x08048558`, `0x08048dd8`, `0x0804fc50`-`0x0804fcb0` and `0x08056a42`-`0x08056ad4`. The last two were not read here (not found as drive writers; open).

## 3. Ours against it (read in code)
- Gate: `PMR171_VU_CONFIRM 0` (`firmware/txswitch/txswitch.c:36`) refuses V/UHF key-up (`:472`).
- ch1: `vu_cal` (`txswitch.c:447`-`:464`) feeds `txsw_stock_drive` with `power` = `ts+0x27`; `:279`-`:280` take the trim as (int8)(T - 100) and subtracts 4 off band 12: the stock's rule. The model-id-2 case is not in ours (not needed on model 6; not checked for the Q900 or TBR-119).
- ch2: 2 x TX level, 200 on range 1, cap 250 (`:457`-`:460`). The stock's V/UHF ch2 code read here has no 200 step; that came from tx-power.md:6 and isn't confirmed here (open).
- 0x36: `txc_fm_pa36` (`firmware/txcarrier/txcarrier.c:76`-`:88`) with pct `TXC_FM_PA_PCT` 100 (`txcarrier.h:42`): the stock's rule with `ts+0x142` clear.
- I/Q factor: ours' rule is HF's (`eepromcal_hfp_factor`, `eepromcal/eepromcal.c:610`-`:640`); nothing in `eepromcal.c` reads `ts+0x5d0`, `+0x5d1` or `+0x5d6` (searched). Ours has no V/UHF factor rule yet (not found).

## 4. The prediction row 21 checks (stock, 2 m FM, range 0, settings 1 and 2)
1. DAC1 DOR1 equals 4 x (`ts+0x27` + `ts+0x179` - 100), floored at 0 and capped at 250, from the same sitting's reads, and reads the same at settings 1 and 2.
2. DAC1 DOR2 equals 2 x store `+0x2b9 + ts+0xab`, capped at 250, the same at settings 1 and 2.
3. BK4819 0x36 (cache `0x24000b5c`) is 0xFF90 | min(store `+0x2a8+band`, 7) on model 6, the same at both; store `+0x2e0` reads 100.
4. `ts+0x44` at setting 2 is twice its value at setting 1: `ts+0x5d0` x `ts+0x5d6` / 10000 x S / 20.
5. Reads that test the conditions: `ts+0x5cf` (2), `ts+0x5a2`, `ts+0x5bd`, `ts+0x142` and `ts+0x5b0` (0), `ts+0xb3`, `ts+0x128` (0), store `+0x2df`.
If RF differs between settings 1 and 2 while items 1-3 hold, the factor in item 4 is what changes it. If RF doesn't differ, the stock's V/UHF power setting does nothing on this unit, which would fit the forum report of low V/UHF power (stock-firmware.md § 7).

## Docs out of date
- tx-power-b.md:27 (the -4 on index 12; it is off 2 m); stock-firmware.md § 6 per-band TX level (it said V/UHF ch1 takes the power-scaled level: fixed here); drive-gate.md § 2 last sentence (now answered).

## Next
Row 21 on the radio with item 5's reads added; then the 0x36 mode-5 skip and `0x0804fc50`, `0x08056a42` as a static follow-up.
