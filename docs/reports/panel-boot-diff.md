# panel-boot-diff: the boot test's panel path against the full image's (read only)

Branch `panel-boot-diff`, base master 9ad8823. Fork `pmr171` ebc3f03b (paths under `uhsdr/mchf-eclipse/`), `firmware/expander/expander.c` here, `build/flash/rx-ebc3f03b.elf` (objdump). No code changes, builds or device calls.

## Start-up order in the full image (question 1)
1. `Pmr171Expander_Init` (`hardware/uhsdr_board.c:277`): `expander_start` writes exp 0 output 0x0000, then config 0x00C0 (`expander.c:13`, `:57-61`), so bit 5, the panel reset, becomes an output at 0: the panel is held in reset from here.
2. `Pmr171RfPath_Init`, `Pmr171Pll_Init`, `Pmr171Bk_Init` (the last only sets a hook, `pmr171_bk4819_glue.c:62`: no SPI2 traffic).
3. `Pmr171Expander_PanelReset` (`uhsdr_board.c:285`, `pmr171_expander_glue.c:199-206`): bit 5 high, 1 ms, low, 10 ms, high, 300 ms. Synchronous bit-banged I2C writes, nothing queued or deferred.
4. `UiLcdHy28_Init` (`uhsdr_board.c:303`): backlight pin, `UiLcdHy28_GpioInit`, `UiLcdHy28_SpiInit` (mode 0), then `St7789_Init`: 0x01, 150 ms, 0x11.
So the reset ends high about 300 ms before the first command. Later exp 0 writes are bit 3 only (speaker amp on and off, `glue:195`, `:217`); `put()` writes the cached 16 bits (`expander.c:76-92`), so bit 5 stays high. The boot test never writes the expander: the reset stays as the stock bootloader or power-on left it, and the panel gets only its software reset.

## Differences, ranked by how likely each explains a panel that takes no commands
| # | Point | Boot test (lit) | Full image (black) | Likely |
|---|---|---|---|---|
| 1 | SPI2 pins between bytes | AFCNTR set (`pmr171_boot_test.c:226`): SPI2 always drives SCK and MOSI; SPE on throughout, one endless transfer (`:227-234`), byte by TXP/RXP (`:242-257`) | `MasterKeepIOState` DISABLE (`basesw/ovi40-h7/Src/spi.c:89`, kept by the re-init in `UiLcdHy28_SpiInit`); each byte is its own `HAL_SPI_TransmitReceive` (`ui_lcd_hy28.c:862-873`), which ends by clearing SPE, so SCK and MOSI go undriven after every byte while the select is low. A board pull-up or coupling on SCK gives an extra rising edge per byte: every byte slips a bit. `spi-speed`'s internal pull-downs (about 40 kohm) can lose to a stronger board pull-up | high |
| 2 | Panel hardware reset | never driven by us | held low from `expander_start`, pulsed, ends high; the diag shows the writes acknowledged, not the pin's level. If bit 5 is not the reset as numbered (port 0 low byte first, `expander.c:44`), or one of exp 0 bits 0-4, now driven low, matters to the panel, the panel stays in reset | medium |
| 3 | Select and D/C order | D/C set, then select low (`boot_test.c:274-282`) | select low, then D/C (`ui_lcd_hy28.c:2340-2346`); D/C is sampled at the 8th clock, so it has settled | low |
| 4 | Other SPI2 users | none | none after the panel: `HAL_SPI_Init` is called only from `main` (MX_SPI2/3/6) and `Board_InitMinimal` (the display), plus `hmc1023_ll_spi_tx` on SPI6 (objdump; `hardware/uhsdr_hmc1023.c:20`, `:59`); touch is off (`uhsdr_board.c:223`, `ui_lcd_hy28.c:2886`); the BK4819 sends only with the panel's select high, mode unchanged, and only after the first receive change (`pmr171_bk4819_glue.c:24-44`); fills by DMA come after the start-up | low |
| 5 | Pins at the first command | PI1-PI3 AF5 high speed pull-down; PD7, PI8 high; PD2 low; PB13, PG3, PD6, PG7 high (`boot_test.c:183-212`) | the same set (`ui_lcd_hy28.c:701-745`), PI1-PI3 low speed no pull in ebc3f03b (stock-like in `spi-speed`), PD2 set up before detection (`:2693`). PI0, PI10, PI11, PG11: set by neither image, and nothing in ours resets GPIO (no force reset found), so both inherit the bootloader's state; the boot test lit without them, so none is a supply, enable or second select the panel needs | low |
| 6 | NSS pulse, idleness, FIFO | NSSP off, idleness 0, FIFO 1 | NSSP on (`spi.c:81`, no effect with a software select), idleness 0, FIFO 1 (`:83-88`) | low |
| 7 | Kernel clock, rate | 64 MHz /8 | 96 MHz /8; /16 tried in the run | ruled out |

## Experiment images, one variable each
1. `basesw/ovi40-h7/Src/spi.c`, `MX_SPI2_Init`: `hspi2.Init.MasterKeepIOState = SPI_MASTER_KEEP_IO_STATE_ENABLE`. Nothing else. If the screen shows the UI, this is the cause; keep it for the merge.
2. `firmware/expander/expander.c`, `expander_startup[0]`: config 0x00C0 to 0x00E0 (bit 5 an input), so the reset line floats to its pull-up as in the boot test and the pulse does nothing; the software reset remains. Add to the diag (no change in behaviour): exp 0's input port (`expander_read_inputs`, reg 0) after `Pmr171Expander_PanelReset`, to read bit 5's real level.
3. `drivers/ui/lcd/ui_lcd_hy28.c`, `UiLcdHy28_St7789_BusWrite`: call the D/C prepare before `UiLcdHy28_SpiLcdCsEnable`, as the boot test.

## The fan (question 5)
PG12 is the fan (`pmr171_full_pins.h:60-61`) and SPI6_MISO in the OVI40 base: `MX_SPI6_Init` runs in `main` (`main.c:175`), and SPI6's MSP lists PG12-PG14 (`spi.c:356`, the de-init; the init's pin line not read, a guess that it sets PG12 AF5). Earliest point: `Pmr171Power_HoldEarly` (`drivers/pmr171/pmr171_power_glue.c:12`), right after PC13: enable the GPIOG clock, write PG12 low, then set it output push-pull (level before mode). Then, under `PMR171_BOARD`, leave PG12 out of SPI6's MSP pin list in `spi.c`, or SPI6's set-up hands it back to the SPI.

## Next
- Build experiment 1 alone (fork branch off `spi-speed`) and flash it in the next receive run; if still black, experiment 2 with the bit 5 read-back.
- The fan change goes in its own fork branch with the pin check (`tools/check-pmr171-pins.py`) run on it.
- Docs out of date: `docs/reports/panel-trace.md` § 4 lacks the keep-IO-state row.
