# tx-power: the drive DAC by power step; recheck finding A (8 Dec 2026)
Brief `docs/briefs/tx-power.md`. Main `a6fecdbd` (code), fork `83bee5f6`; static only, no device.

## The formula (static, SWD dump; full form with every address in `docs/hardware-reference.md`, TX DAC values)
- HF, ch2 `0x08045f54`: v = 2 x `ts+0x23` + 5; x (1 + (T[i]-100)/100) truncated (T = `ts+0x16d+i`, `+0x17f+i` with range `ts+0x128` 1; factor 1 past index 17); x (1 + (g-100)/100) truncated, g float `0x24017014+0x30`; +25 with both `0x2405e1ec` bytes; doubled on index 0-3; 200 above index 3 with range 1; cap 250. HF ch1: min(2 x TX level `0x24017014+0x2b9+i`, 250).
- VHF/UHF, ch1 `0x08045590`: 4 x (`ts+0x27` (less 4 off index 12) + (int8)(T[i]-100)), 0 below 0, cap 250; the 20% cut needs model 0-2 (never the PMR-171). Ch2: 2 x TX level, 200 with range 1, cap 250. Matches setup-trace-3 §1.
- Finding: the power-scaled channel is 2 on HF and 1 on VHF/UHF, so the row's single `TXSW_K_DAC_ROLES` can't describe both; the row now names it per band (`dac_step_ch` {2, 1}).
- Not settled: which `ts+0x23`/`ts+0x27` value (and watts) each of our power steps is; what sets range and `0x2405d2d0`; g (our import doesn't load it).

## Built
- `firmware/txswitch/txswitch.c:156` `txsw_stock_drive` (the formula, the stock's float steps), `:185` `txsw_step_refused`, `:193` `txsw_drive_step`, `:211` the latch; `txswitch.h` `txsw_power_t`, `TXSW_K_DRIVE_STEPS`.
- Glue (fork) `pmr171_txswitch_glue.c:36` `power()` returns NULL (not settled), `:47` the key-up refuses as not known when the gate is set and the step isn't settled, `:66` `KeyOps` latches the key-up frequency; `DriveOps`, `MoveRefused`, `UnkeyOps` use the latch.
- Gate: `TXSW_K_DRIVE_STEPS` clear, so every step uses the row's filled (lowest step's) value, as before. The one edit that lifts it: `PMR171_DRIVE_STEPS 1` (`txswitch.c:32`), once the sitting's keyed reads at two power steps match; then `power()` must be filled, or every key-up is refused as not known. The bit sits outside the needed set, so `txsw_missing` and the fill test are unchanged. TX lock, TX range, fold-back and every protection untouched.

## Tests (`test_txswitch`, made-up values; each removal run on a copy, failures counted)
- Formula: spot values and every index 0-17 x power 0-50 (HF, both ranges) and 11-15 x 0-50 (VHF/UHF). Gain step merged into one multiply: 4 fail; doubling out: 410; range-1 cap out: 1; sxtb out: 1; index-12 rule out: 51.
- Gate (clear: filled value whatever the power, set: formula on the band's channel, NULL refused): gate check out: 12 fail.
- Finding A (keyed at 14.2 MHz, a check at 145 MHz, the move still refused): `txsw_latch_check` also writing `key_hz`: 2 fail.

## Checks
Pending.

## Next
- The sitting: keyed DOR1/DOR2 reads at two power steps, with `ts+0x23`, `ts+0x27`, `ts+0x128`, `0x2405d2d0` and the float `0x24017014+0x30`; then a job fills `power()` (our step to the stock's setting, g imported) and sets the bit.
