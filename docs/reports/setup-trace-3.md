# setup-trace-3: when the per-band TX level applies, the DAC1 channels, the trims' bands

Brief `docs/briefs/setup-trace-3.md`; docs only, static reading of the SWD backup's app with `tools/stock-ana.sh` and a listing outside every repository (deleted). `ts` = `0x2405d3a0`, struct = `0x24017014`. 29 Nov 2026.

## 1. Ids 547-562 and DAC1 (high for the code read, low-medium for bias versus drive)
- Correction to setup-trace-2: `0x08045590` writes DAC1 channel 1 (PA4) through `0x0806cf28`, which sets v/4, v/2 then v (a ramp); `0x08045f54` writes channel 2 (PA5) through `0x0806cf58`. Both are HAL DAC set value, 8-bit right-aligned. What PA4 and PA5 reach on the board is not in the hardware reference. The row never scales with the power setting: a fixed per-band level, likely bias, on the channel the band group's drive does not use (low-medium).
- Gate `0x0804ee70`: the current frequency's band index is 11-15 with region `ts+0x5bd` ALL or AIR, 12-13 with ITU 1-3 (the VHF/UHF group). `0x2405d2d0` byte 0 (writer not found; the EXTI handler reads it) forces channel 1's VHF/UHF path.
- Channel 2: VHF/UHF group, 2 x id[`ts+0xab`]. HF: (2 x `ts+0x23` + 5) x (1 + (power table[band] - 100)/100) x (1 + (float struct `+0x30` - 100)/100), +25 when both bytes of `0x2405e1ec` are set; the power table is id 1 (`ts+0x16d`, or `+0x17f` with power range `ts+0x128` = 1). Then: band index 3 or lower doubled again; cap 250, or 200 on bands above 3 with range 1.
- Channel 1: HF (and the flag clear), min(2 x id[`ts+0xab`], 250). VHF/UHF: 4 x (`ts+0x27` + power table entry - 100), entry 12 on band index 12 (`0x0804fce4`), else `ts+0xab`'s with `ts+0x27` less 4; cut by up to 20% when model `ts+0x5a2` is 2 or lower, `ts+0x27` is 38 and a value at `0x24034004` is 1500-1700; cap 250.
- When: `0x08045590` has 6 call sites, `0x08045f54` 11; the key-up pair `0x0804773e` is one, `0x080482c0`-`0x0804848a`, `0x080492d8`, `0x08049070` sit in the setup screen code (likely re-applying an edit); `0x080427d6`, `0x0804cb66`, `0x0805ce0e`, `0x080731b8` not read. Whether any runs while keyed: not read (medium). No mode test in either writer (high).

## 2. SWR and forward trims' index: not found
- No halfword read in the listing indexes off a load of `0x24017014` within 16 instructions (by `lsl #1`, `+0xc` or `+0x264`), so the trims are reached another way. Slot k = band index k stays assumed, low-medium.

## 3. Ids 563-578: low
- `0x0804d6d2` is clamp(v, lo, hi): `0x0807ee40` returns clamp(id[band] x struct `+0x2e0` / 100, 0, 7), a 3-bit level. Callers `0x08048bc2` (setup screen code), `0x0807f054`, `0x0807f19c`; consumer not read.

## Import table for the building job
| Ids | Band per id | Drives | Default, range | UHSDR |
|---|---|---|---|---|
| 547-562 | slot k = band index k (`ts+0xab`, medium) | 2 x value to DAC1: channel 2 on VHF/UHF, channel 1 on HF | 70, 0-100 | stock-only (UHSDR's PA bias is one value) |
| 499-509, 527-531 | slot k = band k, assumed (low-medium) | forward W x (1 + (v - 100)/100) | 40, 0-200 | stock-only |
| 45-55, 496-498 | slot k = band k, assumed (low-medium) | SWR x v/100 | 100, 0-200 | stock-only |
| 563-578 | frequency band index | 3-bit level, unknown | 7, 0-7 | leave out |

## Commits and checks
- `0fd664d`: this report, `docs/stock-firmware.md` § 6's TX level bullet, `docs/reports/setup-trace.md` rows 45-55, 499-509, 547-562, 563-578, in place. `make -s -C firmware check test` on `0fd664d`: exit 0, txprotect 0 failed; si5351 and flash store skipped (no `uhsdr/`). 12 of 14 calls. No device, build or fork.

## Next
- Read `0x080427d6`, `0x0805ce0e`, `0x080731b8` (re-apply while keyed?), the consumer of `0x0807ee40`, what writes `0x2405d2d0`, and find the trims' readers through `xref 0x24017014` per site.
