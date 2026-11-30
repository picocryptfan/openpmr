# first-boot-2: the boot test's SPI2 start-up

Brief: `docs/briefs/first-boot-2.md`. Branches `first-boot-2` in both repositories. No device calls.

## Cause

- `boot_spi2` at fork `0a8aab2b` wrote `CR1 = 0`, then `CFG2 = AFCNTR | SSM | MASTER` with SSI still 0. With software select (SSM 1) the internal select is SSI, and SSI 0 is the active level (SSIOP 0), so a master sees its select pulled active: a mode fault. A mode fault sets MODF and clears SPE and MASTER. The probe's registers show exactly that: SR `0x202` (TXP, MODF), CR1 `0x1000` (SSI only), CFG2 `0x84000000` (AFCNTR, SSM; MASTER gone). The later writes of SSI and SPE could not bring it back: SPE stays clear while MODF is set. The panel's first byte then waited on RXP for ever (`spi2_byte`, line 203). `HAL_SPI_Init` sets SSI before it writes CFG2, which is why the full firmware's SPI2 doesn't do this.
- One line of the brief disagrees with the code: `boot_clocks` did set SPI123SEL to `pll3_p` and started PLL3 (through `HAL_RCCEx_PeriphCLKConfig`), so `0x2041` is our own value, not only the bootloader's. Whether PLL3 was running was never read: `core-state` now reads `RCC_CR`. The mode fault alone explains the registers.

## What changed

- Fork `8e7973da`, `drivers/pmr171/pmr171_boot_test.c`:
  - SPI2: SPE off, then SSI 1, then all flags cleared through IFCR, then CFG1, CFG2 and CR2, then SPE. After SPE, and again after CSTART, any of MODF, OVR, UDR, CRCE, TIFRE or TSERF, or SPE or MASTER found clear, is a stage failure.
  - Kernel clock: SPI123SEL is `per_ck`, CKPERSEL is HSI. HSI is set on, divider /1, and waited for (HSIRDY and HSIDIVF), so 64 MHz / 8 = 8 MHz on SCK. PLL3 is no longer started. Both selects are read back; a wrong value fails stage 2.
  - No endless waits: VOSRDY and HSI waits fail stage 2 (`0xEE000002`). `spi2_byte`'s TXP and RXP waits fail on a fault flag or after 10^6 reads of SR. Stage 4 failures write `0xEE04xxxx` and panel failures (any byte sent) write `0xEE05xxxx`, `xxxx` the low 16 bits of SR. A panel byte that fails while the stage word still reads 4 comes out as `0xEE05`. HAL's own waits are bounded by its tick timeouts, and `HAL_Delay` by SysTick, which the first flash showed counting.
  - The heartbeat stays 40 bytes. The pin allow-list didn't change, and TX stays compiled out.
- Main `33dfe76`, `tools/swd/run.py` and its tests:
  - `heartbeat` decodes `0xEE04xxxx` / `0xEE05xxxx` as "failed at stage 4 (SPI2)" / "stage 5 (panel)", with SR and its flags by name.
  - New reset row `core-state --reset [ELF]`. It sends only these reads: `uwTick` (when the ELF has the symbol), SysTick 3 words, ICSR, VTOR, SPI2 6 words, `RCC_CR`, `RCC_APB1LENR`, `RCC_D2CCIP1R` and the heartbeat. Then halt, `reg pc`, `reg lr`, `reg xPSR`, `reg primask` and resume. `check_ops` refuses anything but that exact list, with the `uwTick` read only at an aligned RAM address. With the ELF, the PC is named by its function (from the symbol table) and its line (from `arm-none-eabi-addr2line`, if installed).
  - Changed wording: "only flash-boot-test and core-state take a file", and the `--reset` list names four rows. The three old tests that check these messages now use the new text.
- `first-boot.md`'s stage table, new rows: `0xEE04xxxx` SPI2 failed (a fault after SPE or CSTART), `0xEE05xxxx` the panel failed (a fault or a wait run out on a byte), `xxxx` SPI2's SR low 16 bits.

## Item 3: the full firmware

- SPI2: not the same fault. `MX_SPI2_Init` goes through `HAL_SPI_Init` (SSI before CFG2), and `SystemClock_Config` sets SPI123SEL to `pll3_p` and configures PLL3 in the same call. No change there, so no full or negtest build was needed.
- Kernel clock selects set by `SystemClock_Config` (`basesw/ovi40-h7/Src/main.c`):
  - D1CCIPR: FMCSEL (D1HCLK).
  - D2CCIP1R: SAI1SEL (PLL2), SAI23SEL (PLL2), SPI123SEL (PLL3).
  - D2CCIP2R: I2C123SEL (D2PCLK1), USBSEL (PLL3).
  - D3CCIPR: I2C4SEL (HSI), ADCSEL (PLL3), SPI6SEL (D3PCLK1). RTC is also set, in BDCR.
- Left to the bootloader, for a later job:
  - D1CCIPR: QSPISEL, SDMMCSEL, CKPERSEL.
  - D2CCIP1R: SPI45SEL, SPDIFSEL, DFSDM1SEL, FDCANSEL, SWPSEL.
  - D2CCIP2R: USART16SEL, USART234578SEL, RNGSEL, CECSEL, LPTIM1SEL. UART7's baud rate depends on USART234578SEL: `pmr171_uart_glue.c` reads it and expects the PCLK value.
  - D3CCIPR: LPUART1SEL, LPTIM2SEL, LPTIM345SEL, SAI4ASEL, SAI4BSEL.

## Image and checks

- `pytest -q tools/swd`: 97 passed (96 plus the three core-state tests, run on the tree of `33dfe76`). Not run: the boot build, the pin and layout checks and `make -C firmware check test`. The call budget ran out while waiting for another build. No image was copied to `build/first-flash/`.
- Waits that hang: `pgrep -o -f build-uhsdr.sh` also matches any shell whose command line has that text in it, including the waiter's own. My waiter (pid 182975, from 03:0x UTC) and my build script (`first-boot-2-logs/run.sh`, pid 185535) each picked one of those and wait until their caps run out: at most 1500 s for 182975, and about 2.5 h for 185535, after which it prints "gave up" without building. The permission check refused stopping them by process group. Better: wait on a pid file the build guard writes, or match with `pgrep -o -x` on the interpreter running the script.

## Next

Stop pids 182975 and 185535 by their process groups. Then, with no other build running, from this worktree: `tools/build-uhsdr.sh firmware-pmr171-boot`, `cp build/uhsdr/fw-i40h7-pmr171-boot.elf build/first-flash/fw-i40h7-pmr171-boot-8e7973da.elf`, and `make -C firmware check test`. Put the warning count and results here.

## After the merge (coordinator)
- Merge check passed on master `1d97e52` and fork `abc81d6b`; the boot image `build/first-flash/fw-i40h7-pmr171-boot-abc81d6b.elf` is its build (this job's own build never ran: the brief's wait matched itself).
- Device, 03:32-03:34 UTC 30 Nov 2026, with the owner's OK: written and read back, heartbeat at stage 6 looping, text on the screen, `core-state` showed SPI2 healthy and the PC in `main`; stock restored and verified at 03:33:44.
