# boot-handover: what the stock bootloader leaves on

Job boot-handover, branch `boot-fix` (main and fork), 2 Dec 2026. No ARM builds, no device calls. Sources: the local stock backup's sector 0 (read locally, nothing of it committed), fork 1572de61 start-up, the R2 and R3 ELFs.

Brief and evidence disagree: CCR 0x60200 is IC (bit 17), BP and STKALIGN; DC (bit 16) is clear, so the D-cache was off at our reset vector.

## Handover list

The bootloader's jump: it checks the app's stack pointer, masks interrupts, clears SysTick's interrupt enable, runs an RCC reset, disables and clears every NVIC interrupt (ICER and ICPR 0-7), unmasks, sets MSP and branches to the app's reset vector at 0x08020000.

| Item | Left by the bootloader | Put back by us | Matters |
|---|---|---|---|
| Caches | I-cache on, D-cache off | 1572de61 turns IC off at the vector; main invalidates, enables both | No for data |
| MPU | On, default map on, region 0 0x60000000, region 1 0x30000000 | MPU_Config disables it, turns off regions it doesn't set, sets 0-2 | No |
| PRIMASK | Clear (unmasked before the jump) | Nothing can fire: NVIC all off, SysTick interrupt off | No |
| NVIC | All disabled, pendings cleared | Drivers enable their own | No |
| SysTick | Counting, interrupt off | HAL_Init sets it up | No |
| VTOR | Its own value | SystemInit sets it | No |
| Clocks | HSI on, SYSCLK set back to HSI, PLL and HSE enables cleared without waiting for the switch, dividers and PLL settings zeroed | SystemInit repeats it after the switch is done; SystemClock_Config | Low: PLL1ON can survive the race (row 1 checks) |
| Voltage scale, supply | As the bootloader set them; its RCC reset leaves PWR alone | SystemClock_Config sets VOS; the supply setting is write-once per power-on | Low; row 3 checks |
| FLASH_ACR | Latency field only; WRHIGHFREQ at its reset value 3 | HAL sets latency | No |
| Flash bank 2 | Nothing: on its normal path only the clock setup reaches flash registers (call graph from its main) | Not needed | No |
| IWDG | Not used (no register reference in sector 0) | - | No |
| Peripherals | Key GPIO reads, an LED or buzzer blink; SPI2, DMA, timers not traced | HAL inits redo what we use | Not checked |
| RAM | Its stack near 0x2407FFF8, globals near 0x24000970, a flag word in SRAM4 0x38000000 (0x55 picks a short start delay) | `.data` and `.bss` set by Reset_Handler; SRAM4 not ours | No |

## The two failures

R3 (fork 1572de61, caches off at the vector) changed neither failure (coordinator, 02:50-02:53 UTC), and the D-cache was off at the vector anyway: the cache mechanism is dropped for both. The bootloader writes nothing to bank 2 on its normal path, so neither failure is its handover. Fork 1572de61 is harmless and fixes nothing.

- Store: R3 also failed after a plain `reset run` (word 1, 0x08140020), so not power-on against reset either. What fits "blank after 16384+ reads and a second issue, our mark a minute later": the program has not started when the read-back runs. Bank 2 programs a 32-byte flash word only once its write buffer is full or FW (FLASH_CR2 bit 6) is set; a word left part-written waits (SR2 WBNE bit 1, QW bit 2) until a later write fills or forces it, then EOP comes late, as store-13 saw. Confidence medium-low; not traced in `uhsdr_flash.c` (left alone per the brief).
- Waterfall: panel DMA runs stop moving while CPU-driven panel writes, the main loop and dim_ticks go on, so the line producer is waiting on a DMA completion it never gets (a busy or done flag left set, or a transfer never started), and no other code path clears it. Confidence medium-low; the waterfall code (rx-waterfall-2/3) not read here.

## Fixes

None in the start-up code: nothing on the list matters that it doesn't already put back.

## Device plan

`docs/device-runs.md`, "Plan: boot-handover", rows 1-4 (written before R3's results; rows 1 and 2 still confirm the handover, row 3 should add SR2 WBNE and QW, CR2 PG and FW).

## Checks

On d06d4bc, finished: test_send_glue_rx: 7 checks, 0 failed; failures: 0 lines

## Next

1. Store (store job): right after the failure read FLASH_SR2 (WBNE, QW) and FLASH_CR2 (PG, FW); check the store writes the whole 32-byte word per program, or sets FW, before its wait.
2. Waterfall: when lines stop, read the panel DMA stream's CR and NDTR and the waterfall driver's busy flag; trace who clears it.
