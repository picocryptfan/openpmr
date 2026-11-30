# first-boot-2: the boot test stopped at SPI2 on the first flash

Agent: pmr171-dev, Opus high (code that runs on the radio). Call budget 35, hard: about 8 for reading, 17 for code and tests, 5 for builds, the last 5 for the report. Written 30 Nov 2026 02:55 UTC by the coordinator. Building lane; both repositories.

## Why

The first flash, 02:52 UTC 30 Nov 2026 (`flash-boot-test` on `build/first-flash/fw-i40h7-pmr171-boot-0a8aab2b.elf`, fork `0a8aab2b`): written and read back fine, the image booted, then stopped. Stock restored and verified at 02:54. What the probe saw, about 45 s after boot:

- Heartbeat: magic ok, stage 4 (SPI2), loop counter 0, no fault record. `uwTick` counting (so SysTick and `HAL_Delay` work), PRIMASK 0, ICSR 0 (thread mode).
- PC in `spi2_byte`'s RXP wait (`drivers/pmr171/pmr171_boot_test.c:203` at `0a8aab2b`).
- SPI2: SR `0x202` (TXP and MODF), CR1 `0x1000` (SSI only: SPE cleared), CFG2 `0x84000000` (AFCNTR and SSM: MASTER cleared), CFG1 `0x20000007`. `RCC_APB1LENR` has SPI2EN.
- `RCC_D2CCIP1R` `0x2041`: SPI123SEL = 2 (`pll3_p`), as the stock bootloader left it; `boot_spi2` never sets it. Whether PLL3 runs after `HAL_RCC_DeInit` is not checked (a guess: it doesn't).

A likely cause (check it against RM0433): `boot_spi2` clears CR1, then writes CFG2 with MASTER and SSM while SSI is 0, so the internal select reads active and the SPI takes a mode fault, which clears MASTER and SPE. `HAL_SPI_Init` sets SSI before it writes CFG2.

## Read only

- The fork: `drivers/pmr171/pmr171_boot_test.c`, its clock set-up, and the full firmware's SPI2 and clock set-up for the PMR-171 (search for `SPI2`, `SPI123`, `PeriphClk`). `docs/reports/first-boot.md`. RM0433 sections on the SPI's mode fault and `RCC_D2CCIP1R`, from your own knowledge or the ST HAL source in the fork (no ST documents in commits).
- `tools/swd/run.py`: the `heartbeat` row and the reset rows' `check_ops` handling (search, don't read the whole file).

## What to do

1. SPI2 in the boot test: SSI set before CFG2 is written; the kernel clock chosen explicitly (`per_ck` from HSI, 64 MHz, as the code's comment intends, or another source you show is running), set before SPI2 starts. After SPE, check SR: MODF or any other fault is a stage failure.
2. No endless waits: every wait in the boot test has a bound. A timeout or fault writes the stage as `0xEE04xxxx` for SPI2 (`xxxx` the low 16 bits of SR) and `0xEE05xxxx` for the panel, then loops so the heartbeat shows it. Keep the heartbeat's 40 bytes; update `first-boot.md`'s table in a line of the new report, not in place.
3. The full firmware: say whether its SPI2 set-up has the same two problems (select order, kernel clock left to the bootloader), and list each kernel clock select (`D1CCIPR`, `D2CCIP1R`, `D2CCIP2R`, `D3CCIPR`) it sets and each it leaves to the bootloader. Fix SPI2 there if it's the same fault; list the others for a later job.
4. The runner: the `heartbeat` row decodes `0xEE04xxxx` and `0xEE05xxxx`. A new row `core-state --reset` sends only: reads of `uwTick` (from the ELF's symbol, given as an argument, or skipped), SysTick `0xE000E010` (3 words), ICSR, VTOR, SPI2 `0x40003800` (6 words), `RCC_CR`, `RCC_APB1LENR`, `RCC_D2CCIP1R`, the heartbeat (10 words); then halt, `reg pc`, `reg lr`, `reg xPSR`, `reg primask`, resume. With the ELF it prints the PC's function and line. `check_ops` holds it to that list. Tests on the stand-in.
5. Builds, one at a time: before each, `p=$(pgrep -o -f build-uhsdr.sh) && timeout 1500 tail --pid=$p -f /dev/null` (the coordinator's merge check may be building). `tools/build-uhsdr.sh firmware-pmr171-boot`; also `firmware-pmr171` and `firmware-pmr171-negtest` if item 3 changed the full firmware (warnings stay 37 and 37, or say why). Copy the boot image to `build/first-flash/fw-i40h7-pmr171-boot-<fork short hash>.elf`.
6. Report `docs/reports/first-boot-2.md` (at most 50 lines): the cause as the code and the registers show it, what changed, item 3's list, the image path, and the commits the checks ran on.

## Leave alone

No device calls: no `openocd`, no runner commands against the probe. TX stays compiled out of the boot test. The pin allow-list changes only if a fix needs it, and the report says why.

## Checks

On the final commits: `tools/build-uhsdr.sh firmware-pmr171-boot` with its pin and layout checks; `~/Work/.venv/bin/python -m pytest -q tools/swd`; `make -C firmware check test`.

## Done when

Both branches `first-boot-2` are pushed with the checks passing. Hand back at most 12 lines.

## After

The coordinator merges, then with the owner's OK flashes the new image (`flash-boot-test`, `heartbeat`, `core-state --reset`, `restore-app --write`).
