# device-run-1: report

Run 30 Nov 2026 UTC, branch `device-run-1`. Records are in `~/Work/pmr171-re/swd/runs/` (local only).
Stopped at step 3 on exit 2 (a guard refused), as the brief's rule says. Steps 4 and 5 did not run.

## Steps

1. probe: exit 0 (run by the coordinator at 01:26 UTC, record `20261130T012651Z-probe.txt`). 3.19 V, Cortex-M7 r1p1, dev 0x450 rev 0x2003 (STM32H742/743/753/750), RDP level 0. Settles: the probe, guards and MCU revision are as expected; RDP 0 means RAM and flash read.
2. stock-ram: exit 0, record `20261130T012721Z-stock-ram.txt`.
   - SPI4 table at 0x24000ca4: 8 entries of 6 words read.
   - SPI2: clock /4, 8-bit (CFG1 10000007).
   - Expander output words 0-7 at 0x24000b20 read. Not yet compared with `docs/reports/expander-bus.md` (left for the coordinator, who has the record).
   - Variant bytes read (five addresses; values in the record).
3. eeprom-cache: exit 2, record `20261130T012726Z-eeprom-cache.txt`. Refused: the byte at 0x2405d5ee reads 00 before and after, not 0xaa, so the runner does not treat the RAM cache as the stock's EEPROM copy. Nothing saved. Not retried (exit 2).
4. verify-app: not run.
5. gpio --label rx: not run.

## Findings

- The RAM EEPROM-cache guard refused on the store byte. Either the stock had not yet marked its cache valid when read (the radio was found in some state we did not set), or the guard's address or value is wrong for this firmware. No way to tell from this run.
- No calibration, ID or user-store values are in this report.
- No `openocd` left (`pgrep -x openocd` empty).

## Next

Owner or coordinator decides: re-read the store byte after the radio has fully started (power-cycle on its battery, wait), or check `docs/device-runs.md` for the guard's source. Then run `eeprom-cache`, `verify-app` (timeout 600) and `gpio --label rx`, and compare expander words with `docs/reports/expander-bus.md` and pin modes with `docs/pin-map.md`.
