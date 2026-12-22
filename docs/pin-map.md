# PMR-171 GPIO pin map

What the stock firmware (V3.7.6, the app in the SWD backup, linked at `0x08020000`) sets up on each GPIO pin, read statically from the image on 27 Nov 2026. No device was used. The setup columns are facts from the code; the use column is our reading, and the confidence column says how far to trust it.

Reproduce (the image stays local):

```
~/Work/.venv/bin/python -I tools/pinmap/pinmap.py ~/Work/pmr171-re/swd/dump-*/flash_2M.bin --offset 0x20000 --base 0x08020000 --json stock.json
~/Work/.venv/bin/python -I tools/pinmap/pinmap.py build/uhsdr/fw-i40h7.elf --json ref.json
~/Work/.venv/bin/python -I tools/pinmap/table.py stock.json ref.json
~/Work/.venv/bin/python -I tools/pinmap/check.py
```

`pinmap.py` finds `HAL_GPIO_Init`, `HAL_GPIO_WritePin` and the like by their structure, follows constants into every call and every store to the GPIO and RCC registers, and finds (port, pin) tables. `check.py` runs it on the UHSDR OVI40 H7 build, where the pins are known: 84 of the 85 pins `UHSDR_UI_ovi40_config.h` names come out with the right kind of setup (98.8 %). The one miss, `IQ_CLOCK_DIV4_SIG` (PC9), is only written in that build, never set up by a traced call.

In the stock image: 85 `HAL_GPIO_Init` calls (struct form, at `0x08024548`), 82 of them with port and pin known; 97 pins set up; 43 with two anchors, 22 with one, 32 a guess.

## How to read the table

- **setup**: mode (`in`, `in-irq-rise/fall/both`, `out-pp`, `af-pp`, `af-od`, `analog`), pull when not none, alternate function number. Several setups means several code paths set the pin up; which one holds depends on the order they run in.
- **set up at / written at**: code addresses (`HAL_GPIO_Init` calls; `BSRR` stores and `WritePin` calls with a known port and pin).
- **anchors**: what ties the pin to a use: the `__FILE__` string of the setup function, a peripheral clock enabled beside the setup that fits the alternate function, the same pin with the same setup in the OVI40 build, or a call-graph or table link we checked by hand.
- **conf.**: two anchors, one, or guess.
- **OVI40**: `same` when the OVI40 build sets the pin up the same way; otherwise `differs`, with the OVI40 name when its config names the pin.
- Signal names (`SPI2_SCK` and so on) come from the STM32H743 alternate-function table as we know it, not from the image: check them against the datasheet before a board file uses them.

## TX-side pins: confirm by SWD before driving

A wrong pin here could key the PA or switch the wrong filter. Our firmware must not drive any of these until an SWD read of the stock firmware's GPIO registers, in RX and in TX, confirms the use.

| pin | why it is on this list | conf. |
|---|---|---|
| PB1 | TX/RX switch: OVI40 `TXRX_CNTR`, same setup; set and cleared by the stock function that also drives the LEDs (PB9, PB12), as `RadioManagement_SwitchTxRx` does; set on key unless the band check picks PA9 (guess: HF TX) | two |
| PA9 | output cleared and set by helpers the PB1 function calls, and set in the key interrupt: a TX-path control (PA enable, bias or key line); the TX/RX function sets it instead of PB1 when a band check says so (guess: VHF/UHF TX), `docs/hardware-reference.md` § Hardware, TX/RX sequence | one |
| PA5, PA4 | DAC1 outputs, same as OVI40, where `DAC_CH2` sets the PA bias | two |
| PF0, PF1, PF2 | data, clock and latch of a serial step attenuator (0.25 dB per count, 0-31.5 dB): 0.5 dB at start-up, then on variant A above 2 the power step's table A value, sent in receive (`stock-376-pins`, V3.7.6) | medium |
| PC2, PB8, PA10, PG10 | key inputs whose interrupt branch tests the demodulator mode like UHSDR's PTT/paddle handler; PA10 and PG10 share EXTI line 10, so only one can hold it | one |
| PD4 | the main encoder's A line (keys); an input can't key or switch anything, so ours sets it up as the stock does, an input with pull-up on EXTI 4, and the pin check allows nothing else (encoder) | one |
| PB5, PI9 | other inputs with interrupts, use not traced | guess |
| PI1-PI3, PE2, PE6 | SPI2 (BK4819, NOR flash, touch, one more device) and SPI4 (the receive LO, select PB10, its only device: spi4-pll): the selects are traced (board-chips); SPI3 and SPI6 have no handle and no transfers, so PC10-PC12 and PG12-PG14 look unused | one |
| PA8, PA15, PI11 | clock, select and data of a 3-wire bus to a second BK4819, set up on entering DFM (`stock-376-pins`, V3.7.6) | medium |
| PC7 PD7 PF10 PG6 PG7 PG11 PH1 PH4 PH15 PI0 PI8 PI9 PI10 | outputs whose use is not traced: any of them could be a chip select, a filter relay or a PA enable | guess |

## Pins with more than one setup

PA0 PA8 PC9 PC10 PC11 PC12 PD6 PF6 PF7 PF8 PF9 PG12 PG13 PG14 PH8 PH9 PH10 PH11 PH12 PI9 PI11. Some are left over from the OVI40 base (SAI1 on PF6-PF9 while UART7 and the ADC also claim PF6-PF9; SPI6 on PG12-PG14 while Ethernet claims PG13-PG14); some are pins a driver turns between output and input (PH8, PH9-PH12, PC9-PC12). The SAI1 setups never run: the stock never sets up a SAI1 handle (audio-sai), so PD6 and PF6-PF9 keep their other roles. Which setup holds at run time is for the SWD read to settle.

## What differs from OVI40

64 of the 97 pins differ. The display is not on the FMC bus (no FMC pins set up), and not on SPI4 either: SPI4's handle is used only by the receive LO's word writer (spi4-pll). The OVI40 band pins (PG0, PA8, PA10, PG1) are not band outputs here. Ethernet (RMII on PA1, PA2, PA7, PB11, PC1, PC4, PC5, PG13, PG14), USART1/2/3, UART4 and UART7 are new.

## What our full image does

The full firmware (`firmware-pmr171`, fork `drivers/pmr171/pmr171_full_pins.h`, job full-pins) sets up or writes 35 pins and leaves every other pin in its reset state (analog on the H7):

| pins | what it does |
|---|---|
| PC13 | power hold: set high at start-up, cleared by the power-off routine, as the stock does |
| PI1, PI2, PI3, PD7, PI8, PD2 | display: SPI2, select, data/command, backlight |
| PB13, PG3, PD6, PG7 | the other SPI2 selects, held high; only the BK4819 driver lowers PB13, around its writes (full image) |
| PB9, PB12 | green and red LEDs |
| PA11, PA12, PB14, PB15 | USB OTG_FS and OTG_HS (internal full-speed PHY) |
| PA6 | ADC1 battery voltage, analog |
| PD13, PH6, PB4, PB3, PE5, PE4, PB2, PG9 | front panel keys (job keys): the six matrix lines idle as inputs with pull-ups and are driven low one at a time only in the scan; BAND and MENU are inputs |
| PD4, PD5 | the main tuning encoder (job encoder): inputs with pull-ups, PD4 on EXTI 4 at both edges |
| PI4, PI5, PI6, PI7, PA0 | SAI2 to the codec (audio-sai), set up only by the SAI set-up |
| PH7, PH8 | the expander and EEPROM bus, open drain, touched only by its bus hooks (expander-bus). On it, a receive change sets expander 4 (U38) pins 7 and 9-10, and the range's second pair as the stock does: 12-11 below 60 MHz, 3-2 from 60 MHz up (exp4-range); pins 8 and 15 never move |

No TX-side pin is driven, and the only one set up is PD4, as the encoder's input; the DAC is never started, and the RTC output (PC13) is off. `tools/check-pmr171-pins.py --full` holds this on every `firmware-pmr171` build; a driver that needs another pin adds it to the allow-list with its row here.

## Limits

- Not traced: writes whose port or pin is computed at run time, reads of the input registers, and the order setups run in. Four calls stay unresolved: `HAL_GPIO_Init` at `0x0803bf4e` (out), `0x0803bfa6` (in), `0x0806db0c` (out), all with port and pin from variables, and one `WritePin` at `0x0806b1b4`.
- Pins only an unresolved call sets up are missing from the table.
- The key table at `0x080eb1cc` (PD13, PH6, PB4, PB3, PE5, PE4) is linked by its shape, not by a traced loop.

## Pin table

| pin | setup (mode, pull, AF) | set up at | written at | use (our reading) | anchors | conf. | OVI40 |
|---|---|---|---|---|---|---|---|
| PA0 | out-pp down; af-pp AF10 | 0802f696 08030098 | - | SAI2_SD_B (AF10), the stream's input, from the SAI2 set-up; the plain output set-up is elsewhere (audio-sai) | `__FILE__` sai.c; clock SAI2 | two | differs (OVI40: ENC_THREE_CH1) |
| PA1 | af-pp AF11 | 0806580e | - | Ethernet RMII REF_CLK | AF11 with the other RMII pins, one setup function | one | differs (OVI40: ENC_THREE_CH2) |
| PA2 | af-pp AF11 | 0806580e | - | Ethernet MDIO | AF11 with the other RMII pins, one setup function | one | differs |
| PA3 | af-pp up AF7 | 080940f8 | - | USART2_RX | `__FILE__` usart.c; clock USART2 | two | differs (OVI40: ADC2_RET) |
| PA4 | analog | 0802f4a4 | - | DAC1 out 1; OVI40 DAC_CH1 | ADC/DAC clock; OVI40 DAC_CH1 | two | same |
| PA5 | analog | 0802f4a4 | - | DAC1 out 2; OVI40 DAC_CH2, the PA bias in UHSDR | ADC/DAC clock; OVI40 DAC_CH2 | two | same |
| PA6 | analog | 0802f2f6 0802f344 | - | ADC1 input 3, the only ADC1 channel set up: battery voltage, as UHSDR's ADC1_PWR supply sense (board-chips) | ADC/DAC clock; OVI40 ADC1_PWR; channel setup at 0802f1c2 | two | same |
| PA7 | af-pp AF11 | 0806580e | - | Ethernet RMII CRS_DV | AF11 with the other RMII pins, one setup function | one | differs |
| PA8 | in up; out-pp up | 0802f6b8 0806cbec 0807ed60 | - | the second BK4819's clock (3-wire bus, set up for DFM) | stock-376-pins (V3.7.6); OVI40 BAND1 | medium | same |
| PA9 | out-pp down | 0802f696 | 0806d16a 0806d17c 0809529c | TX-path output: cleared and set by helpers the TX/RX function calls, set by the key interrupt; set on key instead of PB1 for some bands (rf-switch) | OVI40 TP_CS; called from the PB1 writer; written in the key interrupt | two | same |
| PA10 | in-irq-both up | 0802f6cc | - | key input on EXTI line 10 (PTT, dit or dah candidate); shares the line with PG10 | its EXTI callback branch tests the demodulator mode, as UHSDR's paddle/PTT handler does | one | differs (OVI40: BAND2) |
| PA11 | af-pp AF10 | 080308fa | - | USB OTG_FS D- | clock USB2OTGFS; OVI40 main | two | same |
| PA12 | af-pp AF10 | 080308fa | - | USB OTG_FS D+ | clock USB2OTGFS; OVI40 main | two | same |
| PA15 | out-pp up | 0807ed4c | - | the second BK4819's select, active low | stock-376-pins (V3.7.6) | medium | differs (OVI40: BUTTON_F1) |
| PB0 | analog | 0802f306 | - | ADC1 input 9: the PA temperature NTC (10 kohm, B 3435, 2 kohm to the 2.5 V reference), read with the battery at 08056728; the fan rule and the over-temperature flag use it (adc-meters) | ADC/DAC clock; the NTC curve at 0806d660 | two | differs (OVI40: BUTTON_BNDM) |
| PB1 | out-pp down | 0802f6e4 0806cc12 | 0806d1ae 0806d1c6 | TX/RX switch; OVI40 TXRX_CNTR | OVI40 TXRX_CNTR; written by the function that also drives PB9 and PB12, as RadioManagement_SwitchTxRx does | two | same |
| PB2 | ? up | 0806db3e | - | BAND key, own pin, low = pressed (code 3) | read in the scan 0x0806dcfc; the USB keyboard's F2 sends code 3 (keys) | one | differs (OVI40: BUTTON_BNDP) |
| PB3 | in up | 0802f716 | - | key matrix line 3 | as PD13 (keys) | two | same |
| PB4 | in up | 0802f716 | - | key matrix line 2 | as PD13 (keys) | two | same |
| PB5 | in-irq-rise down | 0802f740 | - | EXTI 5, rising: resets a timer counter and sends a command (GPS pulse guess); not the encoder | its branch calls 0x0803aff8 and 0x0803b488 (keys) | guess | differs (OVI40: ENC_ONE_CH2) |
| PB6 | af-pp up AF7 | 0809401c | - | USART1_TX | `__FILE__` usart.c; clock USART1 | two | differs (OVI40: I2C1_SCL_PIN) |
| PB7 | af-pp up AF7 | 08094034 | - | USART1_RX | `__FILE__` usart.c; clock USART2 | two | differs (OVI40: I2C1_SDA_PIN) |
| PB8 | in-irq-fall up | 0802f72e | - | key input (PTT, dit or dah candidate) | its EXTI callback branch tests the demodulator mode, as UHSDR's paddle/PTT handler does | one | differs (OVI40: BUTTON_G2) |
| PB9 | out-pp up | 0806cb80 | 0806cf78 0806cf82 | green LED; OVI40 GREEN_LED | OVI40 GREEN_LED; written by the function that also drives PB9 and PB12, as RadioManagement_SwitchTxRx does | two | same |
| PB10 | out-pp up | 0802f704 | 0806b7a2 0806b7c6 | chip select (active low) of the receive LO on SPI4, 24-bit words (board-chips, spi4-pll; driven by our firmware) | cleared before and set after each 3-byte SPI4 transmit | two | differs (OVI40: I2C2_SCL_PIN) |
| PB11 | af-pp AF11 | 0806581c | - | Ethernet RMII TX_EN | AF11 with the other RMII pins, one setup function | one | differs (OVI40: I2C2_SDA_PIN) |
| PB12 | out-pp down; out-pp up | 0802f6e4 0806cb8e | 0806cfa4 0806cfae | red LED, lit on TX; OVI40 RED_LED | OVI40 RED_LED; written by the function that also drives PB9 and PB12, as RadioManagement_SwitchTxRx does | two | same |
| PB13 | out-pp down | 0802f6e4 | 0805f242 0805f29c 0805f2aa | chip select (active low) of the BK4819 transceiver on SPI2 (board-chips) | cleared and set around each 24-bit register write; the other SPI2 selects are set first. Ours: low only in `Pmr171Bk_Send`, which sends nothing while SPI2 is busy or the display (PD7) is selected (bk4819) | two | differs (OVI40: LCD_SCK) |
| PB14 | af-pp AF12 | 08030c12 | - | USB OTG_HS D- (internal FS PHY) | clock USB1OTGHS; OVI40 main | two | same |
| PB15 | af-pp AF12 | 08030c12 | - | USB OTG_HS D+ (internal FS PHY) | clock USB1OTGHS; OVI40 main | two | same |
| PC0 | analog | 0802f3da | - | ADC3 input 10: the hand mic's keys, read at 0806daf0 and 0806db50 (adc-meters) | ADC/DAC clock | two | differs |
| PC1 | af-pp AF11 | 08065828 | - | Ethernet MDC | AF11 with the other RMII pins, one setup function | one | differs (OVI40: BUTTON_M3) |
| PC2 | in-irq-fall up | 0802f752 | - | key input (PTT, dit or dah candidate) | its EXTI callback branch tests the demodulator mode, as UHSDR's paddle/PTT handler does | one | differs (OVI40: LCD_MISO) |
| PC4 | af-pp AF11 | 08065828 | - | Ethernet RMII RXD0 | AF11 with the other RMII pins, one setup function | one | differs (OVI40: BUTTON_STEPM) |
| PC5 | af-pp AF11 | 08065828 | - | Ethernet RMII RXD1 | AF11 with the other RMII pins, one setup function | one | differs (OVI40: BUTTON_STEPP) |
| PC7 | out-pp | 0808f1ce | - | output, use not traced | - | guess | differs (OVI40: FREQ_ENC_CH2) |
| PC8 | in | 0806cbb2 | - | key, own pin, low = pressed (code 16): power-button candidate | read in the scan 0x0806dcfc (keys) | guess | same |
| PC9 | af-pp AF0; out-pp; in | 0802f932 0808f11c 0808f2cc +1 | 0808f2d8 | SCT3258 host port D0 when DMR runs (the same byte routines, GPIOH address minus 0x1400); other set-ups also present (MCO2) | dmr-1 | high | differs (OVI40: IQ_CLOCK_DIV4_SIG) |
| PC10 | af-pp AF6; out-pp; in | 080302ec 0808f11c 0808f2cc +1 | 0808f2d8 | SCT3258 host port D1 when DMR runs, as PC9; also set up as SPI3_SCK | dmr-1; `__FILE__` spi.c | high | same |
| PC11 | af-pp AF6; out-pp; in | 080302ec 0808f11c 0808f2cc +1 | 0808f2d8 | SCT3258 host port D2 when DMR runs, as PC9; also set up as SPI3_MISO | dmr-1; `__FILE__` spi.c | high | same |
| PC12 | af-pp AF6; out-pp; in | 080302ec 0808f11c 0808f2cc +1 | 0808f2d8 | SCT3258 host port D3 when DMR runs, as PC9; also set up as SPI3_MOSI | dmr-1; `__FILE__` spi.c | high | same |
| PC13 | out-pp up | 0802f766 | 0806cd2e 0806cd44 | power hold: set high early in `main` (its 11th call), cleared by the shutdown routine (board-chips) | the same helper also drives two expander outputs | two | differs (unused) |
| PD2 | out-pp | 0802f778 0803bede | 0803bee2 0803bef2 0803befa | display backlight; OVI40 LCD_BACKLIGHT | OVI40 LCD_BACKLIGHT; written from the display start-up path | two | same |
| PD3 | out-pp | 0802f778 0803bf60 | - | set up as the display reset (OVI40 LCD_RESET) but never written: the panel is reset through expander 0 bit 5 | display GPIO setup; the reset routine drives the expander (board-io) | one | same |
| PD4 | in-irq-both up | 0805ea38 | - | encoder A, EXTI 4 both edges; ours: the same, set up only in the encoder set-up, never an output (encoder) | its handler 0x0805ea84 compares PD4 with PD5 and steps a count (keys) | one | differs (OVI40: LCD_RD) |
| PD5 | in up | 0805ea26 | - | encoder B; ours: the same, read at each PD4 edge (encoder) | read with PD4 at each PD4 edge (keys) | one | differs (OVI40: LCD_WR) |
| PD6 | out-pp; af-pp AF6 | 0802f778 0802fed6 | - | SAI1_SD_A (codec), or an output: both set up | `__FILE__` sai.c; clock SAI1; OVI40 HAL_SAI_InitProtocol.constprop.0 | two | same |
| PD7 | out-pp | 0802f778 | - | display chip select (active low), as OVI40 LCD_CSA | select port and pin of the SPI display entries; set low and high around each display byte (board-io) | two | differs (OVI40: LCD_CSA) |
| PD8 | af-pp up AF7 | 080941e0 | - | USART3_TX | `__FILE__` usart.c; clock USART3 | two | differs (OVI40: LCD_D13) |
| PD9 | af-pp up AF7 | 080941e0 | - | USART3_RX | `__FILE__` usart.c; clock USART3 | two | differs (OVI40: LCD_D14) |
| PD13 | in up | 0802f78c | - | key matrix line 0 (driven low and read in turn) | matrix scan 0x0806dcfc over the line table 0x080eb1cc; key table 0x080eb220 (keys) | one | differs (OVI40: ENC_TWO_CH2) |
| PE2 | af-pp down AF5 | 0803033a | - | SPI4_SCK | `__FILE__` spi.c; clock SPI4 | two | differs (OVI40: BUTTON_F2) |
| PE3 | out-pp up | 0802f7a2 080657f6 | - | output, set up again by the Ethernet setup: likely the PHY reset | same function as the RMII pins | one | differs (OVI40: BUTTON_F4) |
| PE4 | in up | 0802f7b4 | - | key matrix line 5 | as PD13 (keys) | two | same |
| PE5 | in up | 0802f7b4 | - | key matrix line 4 | as PD13 (keys) | two | same |
| PE6 | af-pp down AF5 | 0803033a | - | SPI4_MOSI | `__FILE__` spi.c; clock SPI4 | two | differs |
| PF0 | out-pp down | 0802f7de | - | step attenuator data, 8 bits least significant first | stock-376-pins (V3.7.6) | medium | differs (OVI40: BUTTON_M1) |
| PF1 | out-pp down | 0802f7de | - | step attenuator clock | stock-376-pins (V3.7.6); OVI40 main | medium | same |
| PF2 | out-pp down | 0802f7de | - | step attenuator latch | stock-376-pins (V3.7.6); OVI40 main | medium | same |
| PF6 | af-pp AF6; af-pp up AF7 | 0802ff6c 08093f92 | - | UART7_RX or SAI1_SD_B: both set up | `__FILE__` sai.c,usart.c; clock SAI1/UART7; OVI40 HAL_SAI_InitProtocol.constprop.0 | two | same |
| PF7 | af-pp AF6; af-pp up AF7 | 0802ff6c 08093f92 | - | UART7_TX or SAI1_MCLK_B: both set up | `__FILE__` sai.c,usart.c; clock SAI1/UART7; OVI40 HAL_SAI_InitProtocol.constprop.0 | two | same |
| PF8 | analog; in up; af-pp AF6 | 0802f3ca 0802f7cc 0802ff6c | - | ADC3 input 7, the hand mic's keys (read at 0806daf0, 0806db50); SAI1_SCK_B or input: three setups | `__FILE__` sai.c; clock SAI1; OVI40 HAL_SAI_InitProtocol.constprop.0 | two | same |
| PF9 | analog; af-pp AF6 | 0802f3ae 0802ff6c | - | ADC3 input 2: reflected power, read with forward (ADC3 input 1, the analog-only pad PC3_C) at 08046638 and 0805cf90 into UHSDR's SWR meter (adc-meters); or SAI1_FS_B | `__FILE__` sai.c; clock SAI1; OVI40 HAL_SAI_InitProtocol.constprop.0 | two | same |
| PF10 | out-pp | 0808f1f2 | - | set high in the DMR module start-up before the reset pulse; role not known (unknowns row 55) | dmr-1 | low | differs (OVI40: BUTTON_E3) |
| PG3 | out-pp | 0802f7f4 | 0806c47e 0806c680 | chip select (active low) of the SPI NOR flash on SPI2 (board-chips); not the display RS | set and cleared around the 25-series commands (06, 03, 02, 20, 35) | two | same pin as OVI40 LCD_RS, different use |
| PG6 | out-pp | 0808f1e0 | - | output, use not traced | - | guess | differs (OVI40: BUTTON_G1) |
| PG7 | out-pp | 0808f204 | 0803bc78 0803bd0a | touch controller select (touch not fitted) | raised before the display prescaler is restored, as UHSDR's touch transfer end (board-io) | one | differs (OVI40: BUTTON_E4) |
| PG9 | in up | 0802f81c | - | MENU key or the encoder push, own pin, low = pressed (code 10) | read in the scan 0x0806dcfc; F9 and ENTER send code 10 (keys) | one | differs |
| PG10 | in-irq-fall up | 0802f830 | - | key input on EXTI line 10 (PTT, dit or dah candidate); shares the line with PA10 | its EXTI callback branch tests the demodulator mode, as UHSDR's paddle/PTT handler does | one | differs |
| PG11 | out-pp | 0808f176 | - | SCT3258 data strobe, pulsed low once per byte both ways | dmr-1 | medium-high | differs (OVI40: BUTTON_G4) |
| PG12 | out-pp up; af-pp AF5 | 0802f80a 08030372 | - | SPI6_MISO, or an output: both set up | `__FILE__` spi.c; clock SPI6; OVI40 HAL_SPI_Init | two | same |
| PG13 | af-pp AF5; af-pp AF11 | 08030372 08065836 | - | Ethernet RMII TXD0; SPI6_SCK also set up | `__FILE__` spi.c; clock SPI6; OVI40 HAL_SPI_Init; AF11 with the other RMII pins, one setup function | two | same |
| PG14 | af-pp AF5; af-pp AF11 | 08030372 08065836 | - | Ethernet RMII TXD1; SPI6_MOSI also set up | `__FILE__` spi.c; clock SPI6; OVI40 HAL_SPI_Init; AF11 with the other RMII pins, one setup function | two | same |
| PH1 | out-pp up | 0806cbd8 | - | output, use not traced | - | guess | differs (OVI40: BUTTON_S18) |
| PH4 | out-pp up | 0806cbd8 | - | output, use not traced | - | guess | differs (unused) |
| PH6 | in up | 0802f842 | - | key matrix line 1 | as PD13 (keys) | one | differs (unused) |
| PH7 | out-pp up | 0805da0c | - | bit-banged I2C clock (SCL) of the expanders, the EEPROM and the codec (WM8731-class, write address 0x34, audio-out); ours: open drain, pull-up, only the bus hooks touch it (expander-bus) | set up with PH8; only ever written, never switched to input (expander-bus) | two | differs (unused) |
| PH8 | out-pp up; in | 0805da0c 0805da3e 0805da92 +6 | - | bit-banged I2C data (SDA) of the expanders and the EEPROM; ours: open drain, pull-up, only the bus hooks touch it (expander-bus) | its mode is switched between output and input inside the software I2C routines, around each ACK and read | two | differs (unused) |
| PH9 | out-pp; in | 0808f12e 0808f2e4 0808f310 | 0808f2f0 | SCT3258 host port D7 (DMR module), bit-banged: byte write `0x0808F224`, read `0x0808F2A4` | dmr-1, dmr-static-2 | high | differs (unused) |
| PH10 | out-pp; in | 0808f12e 0808f2e4 0808f310 | 0808f2f0 | SCT3258 host port D6, as PH9 | dmr-1 | high | differs (unused) |
| PH11 | out-pp; in | 0808f12e 0808f2e4 0808f310 | 0808f2f0 | SCT3258 host port D5, as PH9 | dmr-1 | high | differs (unused) |
| PH12 | out-pp; in | 0808f12e 0808f2e4 0808f310 | 0808f2f0 | SCT3258 host port D4, as PH9 | dmr-1 | high | differs (unused) |
| PH13 | af-pp AF8 | 08093f32 | - | UART4_TX | `__FILE__` usart.c; clock UART4 | two | differs (unused) |
| PH14 | in up | 0808f1a2 | - | SCT3258 output status (HOBIB), polled before reads (`0x0808F0DC`); no interrupt found | dmr-1 | medium | differs (unused) |
| PH15 | out-pp | 0808f18e | - | SCT3258 host port select (HCSN), low for every access (`0x0808EF54`, `0x0808F088`) | dmr-1 | high | differs (unused) |
| PI0 | out-pp | 0808f15e | - | SCT3258 read/write (HWRN, Motorola style): low in writes, high in reads | dmr-1 | medium-high | differs (unused) |
| PI1 | af-pp down AF5 | 0803025c | - | SPI2_SCK | `__FILE__` spi.c; clock SPI2 | two | differs (unused) |
| PI2 | af-pp down AF5 | 0803025c | - | SPI2_MISO | `__FILE__` spi.c; clock SPI2 | two | differs (unused) |
| PI3 | af-pp down AF5 | 0803026a | - | SPI2_MOSI (tool: SPI2 or SPI3) | `__FILE__` spi.c; clock SPI3 | two | differs (unused) |
| PI4 | af-pp AF10 | 08030004 | - | SAI2_MCLK_A, 12.288 MHz (audio-sai) | `__FILE__` sai.c; clock SAI2 | two | differs (unused) |
| PI5 | af-pp AF10 | 08030004 | - | SAI2_SCK_A, 3.072 MHz (audio-sai) | `__FILE__` sai.c; clock SAI2 | two | differs (unused) |
| PI6 | af-pp AF10 | 08030004 | - | SAI2_SD_A, the stream's output (audio-sai) | `__FILE__` sai.c; clock SAI2 | two | differs (unused) |
| PI7 | af-pp AF10 | 08030004 | - | SAI2_FS_A, 48 kHz (audio-sai) | `__FILE__` sai.c; clock SAI2 | two | differs (unused) |
| PI8 | out-pp; ? | 0802f85a 0803bf7a | - | display data/command: high for data, low for a command | BSRR stores in the display's prepare functions and its data write (board-io) | two | differs (unused) |
| PI9 | in down; in-irq-both up; out-pp | 0802f86e 0808f342 0808f36c | - | output, use not traced | - | guess | differs (unused) |
| PI10 | out-pp | 0808f1b8 | - | SCT3258 reset (RSTN): high, low, high in the module start-up `0x0808EFE0` | dmr-1 | medium | differs (unused) |
| PI11 | out-pp up; in | 0807ed74 0807edf2 | - | the second BK4819's data line, turned to an output for each write | stock-376-pins (V3.7.6) | medium | differs (unused) |
