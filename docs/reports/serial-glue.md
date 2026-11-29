# serial-glue: CAT on the RS-232 port, each reply on its frame's own port

Brief: `docs/briefs/serial-glue.md`. No device, no openocd, no flashing.

## Commits
- Here (`serial-glue`): `89786ea` per-interface parsers, 0x0B d11 as the VFO, catsim and hamlib.sh; `c775a55` pin check knows UART7; `6c179e4` hardware-reference serial ports; `241a5d6` the port table and its test (left out of the first commits by mistake: the first builds compiled it uncommitted, so all checks were run again on `241a5d6`); this report.
- Fork (`serial-glue`): `50b33923` UART7 driver, RS-232 split, FT-817 replies to their own link, setting and menu, pins header, Makefile, d11 from the VFO; `cc0c26b0` H7 CMSIS's older name for the noise flag (NCF).

## Items
1. `firmware/cat`: `cat_ctx.parser[CAT_IF_COUNT]`, `cat_rx()` feeds the iface's own parser, drops an iface out of range. Test `t_two_ports`: frames interleaved byte by byte on USB and RS-232 each answered on their own port; a frame split across bursts on USB while RS-232 talks; junk on one port leaves the other's partial frame. With one parser the interleaved case gets no reply (by construction; not run on the old code).
2. Fork `drivers/pmr171/pmr171_uart_glue.[ch]`: UART7 on PF6/PF7 (AF7, pull-up, as the stock), 8N1, overrun detection off as the stock, registers set directly (the HAL UART module is not built). Receive: DMA1 stream 5, circular, 512-byte ring in `.dmamem`, idle-line interrupt on; the main loop drains it (`CatDriver_HandleProtocol` → `rs232_poll`). Send: a 1024-byte queue emptied by the UART7 interrupt (TXE); a reply that doesn't fit is dropped whole, never waited on. Split in `pmr171_cat_glue.c`: A5 A5 opens a frame for `firmware/cat` on `CAT_IF_RS232` until its parser is between frames; every other byte goes to UHSDR's FT-817 driver; never by burst length. A lone A5 is held 20 ms, a partial frame dropped after 500 ms. Kernel clock: PCLK1; if the clock set-up picks another UART7 source, the link stays off (no guess at its rate). PF6/PF7's OVI40 SAI1 set-up was already compiled out (`basesw/ovi40-h7/Src/sai.c`); the pin check now allows PF6/PF7 only as `PMR171_FULL_UART7_*`, set up only in `Pmr171Uart_PinsInit`, never written, and the set-up must be seen.
   FT-817 replies: the driver is one instance, so its replies go to the link that last gave it bytes (`ft817_port`), via `#define CDC_Transmit_FS Pmr171Cat_Ft817Send` and `#define hUsbDeviceFS pmr171_ft817_link` in `pmr171_ft817.c` only; the upstream file is unchanged. Two programs talking FT-817 on both links at once would mix (a limit, like the stock's).
   PTT: A5 PTT on RS-232 goes through `glue_set_ptt`, FT-817 PTT through the FT-817 driver's existing path; no new TX path.
3. Setting `EEPROM_PMR171_RS232` = 438 (`EEPROM_FIRST_UNUSED` 438 → 439), menu "RS-232 CAT" after USB/SDR: OFF, STOCK (the table's baud, 9600; the default), 4800, 9600, 19200, 38400, 57600, 115200. Changes take effect on the next main-loop pass. Default I chose: STOCK rather than a fixed 9600, so a model with another stock baud gets its own.
4. `firmware/cat/cat_ports.[ch]`: rows keyed by model and variant A with any-A and any-model fallbacks, as the tune limits; one row for every model (the stock's one image sets UART7 up without a model test): RS-232 = UART7, PF6 RX, PF7 TX, 9600. The fork looks it up with `pmr171_rfpath_model` and any A, as the tune glue does, and starts only for a UART7/PF6/PF7 row. Test `t_ports`. USART3 untouched.
5. `docs/hardware-reference.md` § Serial ports: uart-trace's table in our words.
6. `cat_status`: `on_channel` → `vfo_b`, filled from `is_vfo_b()` in the glue and the VFO in catsim. `t_status_codec` checks d11 both ways. `hamlib.sh`: vfo-B now expects Hamlib to read VFOB, vfo-A to send `V VFOA` (the old "known" row is gone).

## Checks (all on fork `cc0c26b0` and here `241a5d6`)
- `make -C firmware check test`: exit 0, all suites pass (cat incl. new tests, si5351, flash store 10/10). `make -C firmware hamlib`: 33/33, 6 answers differ from the radio (7 at the base: d11 is the one fixed).
- `both`: 5 and 38 warnings. `firmware-pmr171`: rc 0, 37 warnings (37 at the base), none in a changed file; layout, EEPROM, pins 44 (PF6, PF7 new; was 42), SAI 15/15; EEPROM and pin negative tests ok. negtest: 5 pin problems. boot: rc 0, 4 warnings, pins 11 ok; its only UART7 symbol is the startup's weak `UART7_IRQHandler` alias, no driver code.
- `tools/pinmap/check.py`: 84/85 pass, IDR 4/4. panelsim 5/5, 0 new warnings. pytest in `pmr171/`: 18 passed.

## What a device run would confirm
1. At 9600 on the RS-232 jack, an A5 0x0B request gets its reply there and not on USB (and the same on USB: nothing on RS-232).
2. Menu RS-232 CAT at 115200: Hamlib model 40001 (PMR-171) answers on the jack; Hamlib's FT-817 model answers there too, with USB unplugged.
3. UART7's kernel clock is PCLK1 (else the link stays off; read RCC D2CCIP2R over SWD) and the baud is right.
4. `.dmamem` is DMA-reachable and its cache handling holds (bytes arrive intact through the ring).

## Next
Coordinator: merge the fork's `serial-glue` first, then this one. Later: Bluetooth on USART1 (items 3 and 4 of uart-trace's list).
