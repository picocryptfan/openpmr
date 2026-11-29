# setup-trace-2: per-band TX ids, the PTT press, the TX timer's stop byte

Brief `docs/briefs/setup-trace-2.md`; docs only, static reading of the SWD backup's app with `tools/stock-ana.sh` and a listing kept outside every repository (deleted). `ts` = `0x2405d3a0`, struct = `0x24017014`. 29 Nov 2026 20:40 UTC.

## 1. Per-band rows (slot k = k-th entry; offsets from the stock's descriptors, high)
- 510-520, 524-526 (u16 `+0x286+2k`): 510-519 slots 0-9, 520 10, 524 11, 525 14, 526 15. Read only by the per-band row and its editor (`0x08047c86`, `0x08048f1e`), which show slots 14 and 15; no other reader by offset, register index or literal. Drives: unknown. Low.
- 521-523, 532-544 (u8 `+0x2a8+k`, slots 0-2 then 3-15): read only by the row and editor. Unknown. Low.
- 547-562 (u8 `+0x2b9+k`): at key-up the keying path (`0x0804773e`) calls `0x08045590` then `0x08045f54`. Both take the value of band `ts+0xab`, double it, cap it at 250; `0x08045f54` doubles it again when the frequency's stock band index is 3 or lower and writes it through `0x0806cf58` = HAL DAC set value, channel 2, 8-bit right-aligned (DAC1_OUT2 is PA5). Both paths sit behind tests (`0x0804ee70`, `0x2405d2d0`) not read. High for reader and scaling, medium-high for the DAC channel, medium that `ts+0xab` is the stock band index, low for drive versus bias.
- 563-578 (u8 `+0x2ca+k`): `0x0807ee40` indexes by `0x0804591c` (the stock's frequency-to-band index, high), multiplies by `+0x2e0` (no descriptor) / 100 and passes it to `0x0804d6d2(v, 0, 7)`, not read. Unknown, not shown TX-side. Low.
- protect-trace-4's band list (45-55, 496-498, 499-509, 527-531): the descriptors give the slot of each id (499-509 slots 0-10, 527-531 slots 11-15); that slot k is stock band k stays assumed, as their readers' index was not read. Low-medium.

## Import for TX
- Carry, as stock-only ids (no plain UHSDR match: UHSDR's coupling adjust is per band group and its PA bias one value): 547-562 (TX level), 499-509 and 527-531 (forward trims), 45-55 and 496-498 (SWR trims). Leave out 510-526, 521-544, 563-578 until a reader is read.

## 2. The PTT press: medium-high
- `0x080951d2`, `0x0809528a`, `0x0809529e` sit in one handler that switches on a pin mask (4, 0x10, 0x20, 0x100, 0x200, 0x400): the HAL EXTI callback pattern. Mask 4 (pin 2, PC2) and 0x400 (pin 10, PG10) read the PTT (`0x0806d1d4`) and set the TX request only when it reads pressed. The request is set on a pin change, so after the TX timer a held PTT needs a release and a new press. The caller from the EXTI interrupt was not read (medium-high). tx-protect matches.

## 3. The TX timer's stop byte (struct `+0`): medium-low
- No descriptor at `+0`-`+0xb`: not a setting. Written only in `0x08047fe4` (no direct callers: a screen handler; sets 1, and r5 after a draw), `0x0804934c` (called by `0x08056fc0`, beside the touch dispatcher; sets 3) and `0x0804ab7c`. All in the setup-screen code, so likely "calibration open"; the VSWR scan was not seen writing it.

## Commits and checks
- `1285793`: this report, `docs/stock-firmware.md` § 6 (a bullet before the setup screen's), `docs/reports/setup-trace.md` rows 510-578 and the TX-side line, in place. Docs only.
- `make -s -C firmware check test` on the report's last commit: exit 0, txprotect 0 failed; si5351 and flash store skipped (no `uhsdr/` in the worktree). 13 of 16 calls. No device, build or fork.

## Next
- Read `0x0804ee70` and `0x2405d2d0` (when 547-562 apply), `0x0804d6d2` (what 563-578 feed), the EXTI interrupt's call into `0x08095180`, and what the forward and SWR trims' readers index by.
