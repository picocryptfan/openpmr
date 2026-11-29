# exp4-pins: report

Running record. Brief: `docs/briefs/exp4-pins.md`.

## Findings
- Brief vs code: pinmap already resolved the `Pmr171Bk_BusFree` read (inlined into `Pmr171Bk_Send`, `ldr [GPIOD,#0x10]; lsls #24`) to PD7 on the base ELF. PG4 is a different read: `UiLcdHy28_TouchscreenDetectPress`, the OVI40 touch IRQ (`TP_IRQ`, GPIOG pin 4, `HAL_GPIO_ReadPin` inlined). The pin-pointers report named the wrong function. High (traced on `build/uhsdr/fw-i40h7-pmr171.elf`).
- A real miss: the pin was looked for only in the next 4 instructions and stopped at any branch, so encoder B (PD5) in `Pmr171Keys_EncoderEdge` was not recorded (its UBFX is 8 instructions on, past a `beq`).

## Done
- pinmap: IDR read pin looked for in 12 instructions on the fall-through path, up to an unconditional branch or a write to the register. `tools/pinmap/check.py` gains 3 IDR cases on the full ELF (PD7 in `Pmr171Bk_Send`, PD4 and PD5 in `Pmr171Keys_EncoderEdge`); before the fix, PD5 failed.

## IDR reads the full check records (base ELF, after the fix: 14)
- `Pmr171Bk_Send` (BusFree inlined) PD7: matches `PMR171_FULL_LCD_CS_PORT/PIN` (GPIOD 7).
- `Pmr171Keys_EncoderInit` PD4; `Pmr171Keys_EncoderEdge` PD4 and PD5 (PD5 new): match ENC_A/ENC_B in `pmr171_keys_glue.c`.
- `Pmr171I2c_SdaRead` PH8: the expander bus SDA.
- `km_read` PD13, PH6, PB4, PB3, PE5: match cases 0-4 in `pmr171_keys_glue.c`. Case 5 (PE4) is still not recorded: its use is not found on the fall-through path. Medium.
- `UiLcdHy28_TouchscreenDetectPress` PG4 (2 reads): OVI40 `TP_IRQ`, GPIOG 4. `Keypad_Scan` PG9, PB2: UHSDR keypad reads; not compared with the config (budget).

## Checks (pinmap commit `22eb0f2`)
- `tools/pinmap/check.py`: 84/85 OVI40 pins (98.8%), IDR cases 3/3, pass.
- `tools/build-uhsdr.sh`: bootloader 5, firmware 40; firmware-pmr171 37, layout, EEPROM and full pins ok, 39 pins, every exception seen; boot 4, pins ok, every exception seen; negtest 37, fails its pin check: 5 problems (2 PA9/PG4, 1 PD4, 2 PB13).
- Not run: `make -C firmware check test` and panelsim (nothing under `firmware/` or the panel changed).

## Not done (call budget)
- Item 2, `rfp_exp4` pins 2-3: the stock's pin 2-3 values per row from 60 MHz up are not in any doc (`bk4819.md` has "not written" there), so they need the stock trace of `0x0806bc70` cases 3-6 first.
- Item 3, the `+0x1f` setting: not traced.
- Item 4, docs: not changed. `docs/pin-map.md` and `docs/hardware-reference.md` should also say PG4 is the touch IRQ read, not the BK4819 bus check, if they repeat the pin-pointers claim.

## Next
- A fresh job from `exp4-pins`: trace `0x0806bc70` cases 3-6 with `tools/stock-ana.sh` for the pin 2-3 values per variant A, then item 2 with tests at 60, 108, 240, 960 MHz; then items 3 and 4; then the builds.
