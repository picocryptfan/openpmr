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

- Store, first start after a restore: not the D-cache. With DC off at the vector, the `.data` copy and `.bss` zero reached RAM, and SCB_EnableDCache had nothing of ours to drop; bank 2 is non-cacheable once MPU_Config runs. The bootloader writes nothing to bank 2 on its normal path. What splits the failing starts from a plain reset is a power-on against a warm reset: uncleared RAM (`.dmamem` 0x30000000-0x30000E00: `dma`, `pixelbuffer`, `rx_dma`; `pmr171_fx_arena` 0x30008000) differs, but none of it is store state, so weak; the supply or voltage scale settling late after a power-on fits store-13's late EOP. Confidence low; plan rows 1 and 3 tell them apart.
- Waterfall stopping at 12 lines on starts that load settings: not the D-cache for the same reason. It tracks settings being loaded, so a loaded value (or its mapping) is the likely cause. Confidence low; plan row 4.
- Fork 1572de61: harmless, but it fixes nothing the evidence shows.

## Fixes

None: nothing on the list matters that our start-up doesn't already put back.

## Device plan

`docs/device-runs.md`, "Plan: boot-handover", rows 1-4, on image R3.

## Checks

Pending.

## Next

1. Run the plan's rows on R3 (starts A and B).
2. If A fails with POR and the supply reads as expected: the store's wait in `uhsdr_flash.c` (`pmr171_flash_idle`) should also wait on bank 2's QW and WBNE flags, not only BSY (store job, not changed here).
3. Waterfall: compare the loaded settings with the defaults, field by field.
