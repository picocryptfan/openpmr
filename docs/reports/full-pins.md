# full-pins: the full firmware touches only the PMR-171 pins it should

Job full-pins, 28 Nov 2026. Brief `docs/briefs/full-pins.md`. Static work only: no device, no openocd.

## Commits

- Fork `full-pins` (from `pmr171` `6e91d40d`): `b048c805` allow-list header `drivers/pmr171/pmr171_full_pins.h`; `52088eb2` no OVI40 start-up pins (`gpio.c`), no pins for ADC2/3, DAC, FMC, I2C1/2/4, SAI1/2, SPI3, SPI6, TIM3/4/5/8, `MX_DAC1_Init` not called, RTC output off; `eaa0c623` `uhsdr_board.c`, `uhsdr_keypad.c`: power hold on PC13, no TX switching, band lines, touch start-up or key pins, key and paddle reads give "released", LED toggles as BSRR writes; `4671e5c4` `ui_lcd_hy28.c`, `codec.c`, `osc_si5351a.c`, `uhsdr_hmc1023.c`: no PD3 reset, touch select, audio PA, IQ clock or HMC1023 select. All under `PMR171_BOARD`; upstream targets compile the old code.
- Here `full-pins`: `0b8416e` `check-pmr171-pins.py --full`; `1ff0d87` `build-uhsdr.sh` runs it, adds `firmware-pmr171-negtest`; `b1a665f` pin map note; this report.

## Pin table (before: `fw-i40h7-pmr171.elf` from `pmr171`; 110 pins, 1 unresolved init)

| pins | set up or written by (OVI40 code) | PMR-171 role (pin map) | verdict, fix |
|---|---|---|---|
| PI1-PI3, PD2, PI8, PB13 | SPI2 MSP, display init (main-screen), backlight | SPI2, display, BK4819 select | matches, kept |
| PD7, PG3, PD6, PG7 | display init as selects, but also FMC AF12 (PD7, PG3), SAI1 AF6 (PD6), pull-up input from `MX_GPIO_Init` and the key table (PG7) | display select, NOR, 4th device, touch selects | hazard: the select's mode depended on start-up order; FMC, SAI, key set-ups cut (`52088eb2`, `eaa0c623`) |
| PB9, PB12 | `Board_Led_Init`, LED writes in the TX switch and menus | green, red LED | matches, kept; toggles as BSRR writes |
| PA11, PA12, PB14, PB15 | USB MSPs | USB FS, HS | matches, kept |
| PA6 | ADC1 MSP | battery ADC | matches, kept |
| PA9 | `MX_GPIO_Init`, `Board_Touchscreen_Init` (out, high), touch transfers | TX-side (VHF/UHF TX?) | hazard: cut (`52088eb2`, `eaa0c623`, `4671e5c4`) |
| PB1 | `MX_GPIO_Init`, `Board_TxRxCntrPin_Init`, `Board_EnableTXSignalPath` in `RadioManagement_SwitchTxRx` | TX-side (TX/RX) | hazard: not set up, TX switch cut off (`eaa0c623`) |
| PA4, PA5 | DAC MSP, `Board_Dac_Init` starts both channels | TX-side (PA bias) | hazard: DAC never set up or started (`52088eb2`, `eaa0c623`) |
| PA8, PA10, PG0 | `MX_GPIO_Init`, `Board_BandCntr_Init`, `Board_SelectLpfBpf` (every frequency change) | PA8, PA10 TX-side; PG0 not mapped | hazard: cut (`eaa0c623`) |
| PF0, PF1, PF2 | `MX_GPIO_Init` (PF0 pull-up input, PF1/PF2 driven low) | TX-side (filter selects?) | hazard: cut (`52088eb2`) |
| PA15 PB5 PB8 PC7 PF10 PG6 PG11 PH1 PG10 | key table (pull-up), encoder AF (PB5, PC7), SAI2 (PG10) | TX-side | hazard: cut (`52088eb2`, `eaa0c623`) |
| PC8 | `Board_PowerDown_Init` (driven low), `Board_Powerdown` | key or power-button input | hazard: cut; power hold moved to PC13 (`eaa0c623`) |
| PD3 | `MX_GPIO_Init`, LCD init, `UiLcdHy28_Reset` pulses | never written by the stock | hazard: cut (`4671e5c4`) |
| PC9 | `Si5351a_ChangeToNextFrequency` | MCO2 or scan line | hazard: cut (`4671e5c4`) |
| PG9 | `hmc1023_init`, HMC1023 transfers | key candidate | hazard: cut (`4671e5c4`) |
| PG5 | `AudioPA_Enable` | not mapped | hazard: cut (`4671e5c4`) |
| PB6 PB7 PB10 PB11 PF14 PF15 | I2C1/2/4 AF open-drain | USART1, SPI4 select, Ethernet, unknown | hazard: cut (`52088eb2`) |
| PD0 PD1 PD4 PD5 PD8-PD10 PD14 PD15 PE7-PE15 | FMC AF12 (OVI40 parallel panel) | USART3, inputs, unknown | hazard: cut (`52088eb2`) |
| PA0 PA2 PC0 PD11 PE6 PF6-PF9 | SAI1/2 AF | Ethernet MDIO, SPI4 MOSI, SAI or UART7 | hazard: cut (`52088eb2`) |
| PC10-PC12, PG12-PG14 | SPI3, SPI6 AF | SPI3 unused, Ethernet TXD | hazard: cut (`52088eb2`) |
| PA1 PB4 PC6 PD12 PD13 | encoder AF (TIM3/4/5/8) | Ethernet REF_CLK, keys, unknown | hazard: cut (`52088eb2`) |
| PF12 PG1 PG8 | `MX_GPIO_Init` outputs, driven low | not mapped | hazard: cut (`52088eb2`) |
| PA7 PB0 PB2 PB3 PC1 PC4 PC5 PE0-PE5 PF4 PF5 PF11 PF13 PG2 PG4 PG15 | `MX_GPIO_Init`, key table: inputs, most pulled up, EXTI on PA7 PE0 PE1 PG2 PG4 | keys, Ethernet RMII, SPI4 SCK, PHY reset, unknown | harmless as inputs, but pulls on driven lines and not their roles: left out (`52088eb2`, `eaa0c623`) |
| PA3, PF3 | ADC2/3 analog | USART2_RX, unknown | harmless (analog is the reset state); left out (`52088eb2`) |

After: 18 pins (PA6 PA11 PA12 PB9 PB12 PB13 PB14 PB15 PC13 PD2 PD6 PD7 PG3 PG7 PI1 PI2 PI3 PI8), 0 unresolved.

Found beside the pins, fixed: the RTC drove RTC_OUT (alarm A, open-drain) on PC13, the power hold (`52088eb2`); key and paddle reads of unset pins read 0, which UHSDR takes as pressed, so every key and both paddles would have read held (`eaa0c623`).

## The check (`tools/check-pmr171-pins.py --full`)

Refuses: a pin set up or written outside the PMR171_FULL_* list; PH7 or PH8 anywhere (no expander function yet); a TX-side pin set up or written outside `RadioManagement_SwitchTxRx`, or there without a `PMR171_FULL_TX_*` entry; a `*_SEL` pin written low; an unresolved port or pin, a GPIO store of an unknown value, a full MODER store setting a pin off the list, a full ODR store; the DAC clock. The boot mode is unchanged.

Negative tests: on the upstream `fw-i40h7.elf` 101 problems (run by every `firmware-pmr171` build); on `firmware-pmr171-negtest` (`-DPMR171_FULL_PINS_NEGTEST` puts `Board_Touchscreen_Init` back) 2 problems, PA9 and PG4. Before the fix the old full image failed with 97.

## Checks, on fork `4671e5c4`, here `1ff0d87`

`both`: bootloader 5 warnings, firmware 40, rc 0. `firmware-pmr171`: 39 warnings (was 40), layout, EEPROM and pin checks ok, both negative tests ok. `firmware-pmr171-boot`: pins ok, 11 of 11. `firmware-pmr171-negtest`: check fails it, ok. panelsim 5/5 scenes; pinmap check 84/85 (pass); `make -C firmware check test` pass.

## Defaults I chose

- PB1 has two anchors, but pin-map's TX-side list says confirm by SWD before driving, so the TX switch is cut off from every pin; the TX state machine still runs.
- Peripherals stay clocked and set up without pins (MSP GPIO lines left out), so code that calls them does not fault; the DAC alone is not set up, so the check can refuse its clock.
- Power hold PC13 replaces the OVI40 POWER_DOWN, as the boot test.

## What TX keying needs

An SWD read of the stock GPIO registers in RX and TX for PB1, PA9, PA4/PA5 (DAC bias), PF0-PF2; then `PMR171_FULL_TX_*` entries, a PMR-171 `Board_EnableTXSignalPath` with the band check that picks PB1 or PA9, and a PTT input (PC2, PB8, PA10, PG10 candidates) from the keys driver. TX stays inside what the filters and PA cover, so the filter driver comes first.

## What later drivers need

- Keys, encoder, expander bus: allow-list entries; the expander job adds its function to the check's PH7/PH8 rule (now: no use at all).
- BK4819 (PB13) and NOR flash (PG3) drivers write their selects low: the `_SEL` rule needs a per-driver exception.
- Audio, LO, codec: their I2C/SAI pins are unknown; today I2C has no pins, so `Osc_Init`, `Si5351a_IsPresent` and the codec time out at start-up (not run anywhere yet).

## Docs made out of date

`docs/pin-map.md` gained "What our full image does". `docs/roadmap.md` item 5 and `STATUS.md` are for the coordinator.

## Next

Coordinator: merge `full-pins` in both repositories. First run of the full image needs the device-hours answer and the owner's OK (no flash write yet).
