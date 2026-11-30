# panel-fix run: images A, B and C on the radio (30 Nov 2026)

Plan: `docs/device-runs.md`, panel-fix. Images in `build/flash/`: A `rx-aafc5dc6.elf` (SPI2 keeps its pins driven between bytes), B `rx-aafc5dc6-m99fa50f.elf` (A, plus the panel reset line left to its pull-up), C `rx-9d9d14f9.elf` (A and B, plus data/command set before the select). Records in `~/Work/pmr171-re/swd/runs/`, 20261130T2053-2103.

## Steps (UTC)
1. 20:53-20:54: verify-app and verify-store matched the backup; save-store, verify-store again.
2. 20:54:23: `gpio --label stock-spi2` on the stock, running.
3. 20:54:34: A flashed and started. Owner: "Backlit black nothing drawing" (the screen had to be woken first). diag at 20:55:30.
4. 20:56:30: B. Owner: black and backlit, woken first again. diag at 20:57:12.
5. 20:58:45: C. Owner: "Screen didn't need to be woken but the screen is black and backlit". diag at 20:59:26.
6. 21:01:41: `gpio --label rx-c-black` on C.
7. 21:02:24: restore-all, then verify-app and verify-store matched (21:03). Owner: "Settings kept".

Refused by the runner and harmless: heartbeat given an ELF (20:55:10), core-state without `--reset` (20:55:17).

## What diag showed (same on A, B and C)
- Display found as type 9, ST7789V, code 0x7789. Panel reset writes all acknowledged, no I2C stalls.
- About 200,000 panel bytes a second, no SPI2 failures, error code 0. Last command 0x2C (memory write), so the UI is drawing.
- SPI2 /8 from pll3_p (12 MHz), 8-bit, mode 0, master, software select, AFCNTR 1.
- Backlight PD2 high, dim ticks moving at 1500 a second.

## The stock against C, pins and SPI2
- Display pins match in mode and level: PI1-PI3 AF5, PD7 and PI8 outputs, PD2 high, the other SPI2 selects (PB13, PG3, PD6) high.
- The stock idles SPI2 disabled, at /4, with AFCNTR 0 and no NSS pulse bit (CFG1 0x10000007, CFG2 0x04400000). So A's change was never what the stock does; it was a guess from the boot test.
- Outputs the stock has and C leaves analog: PI0, PI10, PI11, PG11 and PH15 high; PH1, PH4, PD3, PB1, PG6, PG12 low. PH15, PH1 and PH4 are new to the list in `panel-supply.md`.
- The stock also runs pins C doesn't use: AF11 on PA1, PA2, PA7, PB11, PC1, PC4, PC5 and USART3 on PD8, PD9.

## Settings
Kept after this run's restore. This run had no power-off or cold start on our image; the earlier runs that lost the AF and RF settings had both. The owner doesn't need this chased; step 8 of the plan stays as a cheap check.

## What this rules out
SPI2 pin drive between bytes, the panel reset line, and the D/C-select order. With panel-boot-diff's rows 4, 5 and 7, the ranked list from that report is spent.

## Next
The boot test lit this panel with the same start-up table, and its pin state was never read while it was lit. The pins it inherits from the stock's bootloader are the unknown. Plan in `docs/briefs/panel-diag.md`:
1. Flash the boot test, owner confirms the text, `gpio --label boot-lit`. The diff against `rx-c-black` names any pin that differs on the panel's side.
2. A diagnostic full image: a log of the first 64 panel commands with their times, a read of the panel's status over PI2 (if MISO is wired), and the boot test's screen drawn over the UI 5 s after start. Text on screen means the UI's byte stream is at fault; still black means the hardware state is.
