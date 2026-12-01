# device-run-1: report

Run 30 Nov 2026 UTC, branch `device-run-1`. Records are in `~/Work/pmr171-re/swd/runs/` (local only).
Steps 1-5 all done read-only. Step 3 refused twice, then `save-poll` kept the copy. Steps 4 and 5 ran at 01:29 UTC after the first refusal.

## Steps

1. probe: exit 0 (run by the coordinator at 01:26 UTC, record `20261130T012651Z-probe.txt`). 3.19 V, Cortex-M7 r1p1, dev 0x450 rev 0x2003 (STM32H742/743/753/750), RDP level 0. Settles: the probe, guards and MCU revision are as expected; RDP 0 means RAM and flash read.
2. stock-ram: exit 0, record `20261130T012721Z-stock-ram.txt`.
   - SPI4 table at 0x24000ca4: 8 entries of 6 words read.
   - SPI2: clock /4, 8-bit (CFG1 10000007).
   - Expander output words 0-7 at 0x24000b20 read. Not yet compared with `docs/reports/expander-bus.md` (left for the coordinator, who has the record).
   - Variant bytes read (five addresses; values in the record).
3. eeprom-cache: refused twice, then saved by `save-poll`. Nothing was written to the radio by any of them.
   - 01:27 UTC, exit 2, record `20261130T012726Z-eeprom-cache.txt`. Old guard: the byte at 0x2405d5ee reads 00, not 0xaa, so the cache isn't the stock's EEPROM copy. Nothing saved.
   - 01:49 UTC, record `20261130T014927Z-eeprom-cache.txt`, on the fixed guard. Store byte still 00 before and after ("settings go to the chip"). Refused: the cache header's type isn't a usable EEPROM type, so the stock hasn't copied the chip since boot. Nothing saved.
   - Settles: the stock fills its RAM copy only during a save (`docs/reports/eeprom-guard-2.md`), so a read at idle can't get it. The owner then started a save (long-press MENU twice) while `save-poll` ran. Records `20261130T024846Z-save-poll.txt` (`--cap 900`, refused: the cap must be 1-600 s) and `20261130T024855Z-save-poll.txt` (`--cap 600`): caught the save and kept the copy in the folder `calib-20261130T024855Z` under `~/Work/pmr171-re/swd/` (local only). Guards ok (also IWDG1_SW 1, SWAP_BANK 0); store byte 0x00, header type 16. The calibration backup now exists.
4. verify-app: exit 0, record `20261130T012941Z-verify-app.txt`. Dumped 1179648 bytes (9 sectors of 128 KiB) in 11.4 s; sectors 1-9 match the backup, each sector's hash equal. Dump sha256 starts d8361fb18ad36a91. Settles: the radio's app is the stock image from the backup, unchanged; the restore source holds.
5. gpio --label rx: exit 0, record `20261130T012941Z-gpio-rx.txt`. Ports A-K read: RCC_AHB4ENR 0x010801ff (ports A-I clocks on; J and K off), EXTI CPUPR1 0. Per port MODER, AFRL, AFRH, ODR, IDR are in the record. Settles: the RX-state pin modes and levels; compared below.

## Comparisons

- Step 1 vs expectation: Cortex-M7 r1p1, dev 0x450 rev 0x2003 (STM32H742/743/753/750), RDP level 0 (0xaa), 3.19 V. Match.
- Step 5 vs `docs/pin-map.md` TX-side rows (RX state): no mismatch in mode.
  - PB1 output, low; PA9 output, low; PB9 output, high (green LED); PB12 output, low (red LED off in RX). As the table says.
  - PA4, PA5 analog (DAC). PF0-PF2 outputs, low. PC2, PB8, PA10, PG10, PB5, PI9 inputs. PD4 input. PI1-PI3 AF5 (SPI2), PE2, PE6 AF5 (SPI4).
  - Pins whose use is untraced, in RX: high PA8, PA15, PF10, PG11, PH15, PI0, PI8, PI10, PI11; low PC7, PD7, PG6, PG7, PH1, PH4. All are outputs. PA8 was listed "in up; out-pp up": it is an output here.
  - TX levels still need `gpio --label tx` (not in this run).
- Correction (1 Dec 2026, `panel-diag-run.md`): the comparison below maps the cache by address to the wrong rows; rows are the objects in memory order.
- Step 2 vs `docs/reports/expander-bus.md`. Each word's low half is the 8-bit address (0x40-0x4E) and its high half is read as the cached output (inferred: the layout isn't in the docs). By address, exp 0-7: 0x4400, 0x5ab4, 0x1848, 0x0c03, 0x1280, 0x408e, 0x4028, 0x0820. The report's start-up outputs: 0x0000, 0x0002, 0x2040, 0x0000, 0x0000, 0x0000, 0x0000, 0x0003.
  - Only exp 3's low bits (0x03) match its cached-copy quirk. Every other expander differs from start-up, as expected after the display and receive setup have run.
  - Mismatch that matters: the TX-side bits are not at the start-up level while the radio is receiving. Set bits inside the masks: exp 1 bits 2 and 7 (0x84 of 0x8c), exp 2 bit 3 (0x08 of 0x1e), exp 5 bit 14 (0x4000 of 0x6600), exp 6 bit 14 (0x4000 of 0x7000). `expander-bus.md` says their receive level is the start-up output, and `expander_set` refuses any move off it. Likely these bits follow the band (filter selects), so the mask is too tight for band switching, not unsafe. One band only was read.
- Step 4: the hash result is "match" for sectors 1-9. Sectors 0, 14, 15 are not read by this row.

## Facts for docs

- `docs/pin-map.md`: the RX levels above (confirms PB1, PA9 low in RX; PB9 high, PB12 low); PA8 is an output in RX.
- `docs/hardware-reference.md`: the expander objects at 0x24000b20 hold the address in the low 16 bits and the cached output in the high 16, in the order 0x4c, 0x4a, 0x44, 0x46, 0x48, 0x40, 0x42, 0x4e (not by expander number). SPI2 runs /4, 8-bit; the stock fills its EEPROM RAM copy only during a save (header type 16 after one); store byte stays 0x00 at idle; the stock app is sectors 1-9, unchanged. Variant bytes at 0x2405d96f, 0x2405d942, 0x2405d95d, 0x2405e1ec, 0x24016f8c read 02, 06, 02, 01, 00 on this unit.
- `docs/reports/expander-bus.md`: the receive level of the TX-side bits is band-dependent, to be checked.

## Findings

- No calibration bytes, EEPROM hash, unique id or serial numbers are in this report.
- No `openocd` left by these runs (reports checked at the time of each run; none run for this report).

## Next

Read the masked TX-side bits per receive band (`tune --label F` rows) before `expander_set` is used for band switching; run `gpio --label tx` with the owner's OK for each key-up.
