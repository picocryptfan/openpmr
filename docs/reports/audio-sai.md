# audio-sai: the stock's SAI paths traced, UHSDR's audio start-up matched to them

Brief: `docs/briefs/audio-sai.md`. Agent pmr171-dev, Opus high, 28 Nov 2026. No device, no openocd.

## Commits

- Fork `audio-sai`: `e3e79862` PMR-171 SAI start-up (new `drivers/pmr171/pmr171_sai.c/.h`; guards in `sai.c`, `main.c`, `stm32h7xx_it.c`, `uhsdr_hw_i2s.c`, `codec.c`, `UHSDR_UI_ovi40_config.h`, `Makefile`, `pmr171_full_pins.h`).
- Here `audio-sai`: `ac2bc6b` `tools/saicheck/` and the SAI2 pin rule; `f9e4d89` pinmap branch-state fix; `27b444b` docs; this report.

## The stock's SAI (image at `0x08020000`; HAL init structures, MspInit, DMA start, callbacks)

| fact | SAI2 block A | SAI2 block B | conf. |
|---|---|---|---|
| role | out: audio in RX, IQ in TX | in: IQ in RX, mic path in TX | guess (UHSDR single-codec buffer scheme, mode flag swaps the pointers) |
| mode | master TX, async | slave RX, synchronous to A | two |
| format | I2S standard (free protocol, FS = channel, active low, one bit early), 32-bit data and slots, 2 slots, 64-bit frame, all slots on | same | two |
| clock strobe | data out on the falling edge (CKSTR 1) | sampled on the rising edge | two |
| MCLK | on (NOMCK 0), MCKDIV 1: 12.288 MHz, SCK 3.072 MHz, FS 48 kHz | from A | two |
| pins | PI4 MCLK, PI5 SCK, PI6 SD, PI7 FS, AF10, no pull, low speed | PA0 SD, AF10 | two |
| DMA | DMA2 stream 6, request 89 (SAI2_A), M2P | DMA2 stream 2, request 90 (SAI2_B), P2M | two |
| DMA set-up | circular, FIFO on, threshold full, single bursts, low priority; halfword, then word | same | two |
| buffer | 128 words (64 frames) at `0x30000300` | 128 words at `0x30000500` | two |
| callbacks | TX callbacks empty | half: frames 0-31, full: 32-63, output to the same half of A's buffer | two |

- Start-up: init 16-bit, then 32-bit with word DMA (UHSDR's `Sai32Bits`), RX DMA before TX. Exactly UHSDR with `CODEC_NUM 1` and 32-bit IQ (two).
- SAI1, SAI3: no handle ever set up; the OVI40 SAI1 MspInit (PD6, PF6-PF9, DMA2 streams 0/1) is left in the image but never runs (two). The old peripheral map's "SAI1 voice codec" and "SAI3" were wrong; fixed.
- Codec bus: none found (board-chips: no hardware I2C, no codec writes; not searched again here) (two). Mute, power, amplifier bits: not traced (unknown).

## The codec

One stereo ADC+DAC, the ADDAC QFN, slave to the MCU's MCLK/SCK/FS, 256 fs, 32-bit I2S slots, no control bus: a codec in hardware (pin-set) mode, or a pin-set ADC and DAC pair if a second chip sits nearby. Guess. Markings to look for: `PCM30`, `AK455`, `AK4558`, `CS4270`, `WM87`, `ES7`.

## What the fork changed (all under `PMR171_BOARD`; upstream targets build as before)

- `Pmr171Sai_Init` replaces `MX_SAI1_Init`/`MX_SAI2_Init`: SAI2 only, as the table. `HAL_SAI_MspInit` hands off to `Pmr171Sai_MspInit` (noinline), the only place the SAI2 pins are set up. DMA2 stream 2 IRQ serves block B, stream 6 block A.
- `CODEC_NUM 1`: IQ and audio share the one stream (the union buffers, as on the mcHF). Callbacks on block B; start, stop and 32-bit switch on SAI2 only.
- `codec.c`: `Codec_WriteRegister` does nothing, `Codec_Reset` starts no bus and marks the codec present, `Codec_ReadyForIrqCall` is true. `AudioPA_Volume` does nothing: it wrote the DAC through an unset handle (`hdac.Instance` NULL, so address 0x08 in ITCM) and the DAC is PA bias, TX-side. Nothing TX-side changed.
- Allow-list: `PMR171_FULL_SAI2_*` (PI4-PI7, PA0). The pin check refuses an SAI2 pin set up outside `Pmr171Sai_MspInit`/`HAL_SAI_MspInit`, or written as an output.

## The check that holds it: `tools/saicheck/check.py` (run by `firmware-pmr171`)

Builds `harness.c` with host `cc`, the fork's `pmr171_sai.c` and its own `stm32h7xx_hal_sai.c` (SAI2 and RCC as host memory), runs our start-up and the stock's (values from the table), compares CR1, CR2, FRCR, SLOTR, GCR, the DMA set-up and pins (15 fields, all equal: CR1 A `0x001002e0`, B `0x000006e3`, FRCR `0x00051f3f`, SLOTR `0xffff0180`), checks the stock side against the traced facts, and a negative build left at 16 bits must differ (8 fields). `--table` prints the comparison.

## pinmap fix (needed for the full pin check)

The linear sweep carried register state past an unconditional branch; after this job's layout change it saw `str r5,[r3]` in `mchfMain` with a stale GPIOB in r3 and reported 11 false MODER stores (PB0-PB11). Now, after an unconditional `b`, the state is the one a forward branch brings to that address, else empty. pinmap, boardchips, boardio, rfswitch checks give the same results before and after.

## Checks, here `27b444b`, fork `e3e79862`

- `make -C firmware check test`: exit 0, no failures.
- `build-uhsdr.sh both`: bootloader 5, firmware 40 warnings. `firmware-pmr171`: 37 warnings (39 before), layout, EEPROM, pins (25 pins, all allowed), saicheck pass. `-negtest`: pin check fails, 2 problems on PA9/PG4, as it should. `-boot`: pins ok (11).
- panelsim 5/5 scenes; pinmap check 84/85 pass; boardchips, boardio, rfswitch, calib pass.

## Defaults I chose

- Block B leaves `NoDivider`/`AudioFrequency` unset (0), as the stock; SAI2 clock enabled once by a counter of its own; GPIOI/GPIOA clocks enabled in the MspInit (the stock relies on `MX_GPIO_Init`).
- `HAL_SAI_MspDeInit` left as OVI40's (never called); `Codec_RestartI2S` now a no-op.

## Docs made out of date

- `docs/reports/board-chips.md` and `full-pins.md` ("SAI pins unknown", "codec times out"): superseded here.

## What an SWD read or photo would settle

1. Photo: the ADDAC QFN's marking (and any second chip near it), the speaker amplifier and its enable.
2. SWD in RX: SAI2 A/B CR1, FRCR, SLOTR, DMA2 S2/S6 CR and NDTR, against the table; whether any expander bit mutes the amplifier in TX.
3. Which slot carries the speaker in RX (left or right) and the mic in TX.

## Next

All items of the brief are done; nothing is left over. Next step: the coordinator merges `audio-sai` in both repositories. After that, with the owner's OK, an SWD read in RX of SAI2 A/B CR1, FRCR and SLOTR and DMA2 streams 2 and 6, checked against the table above. Then the amplifier and mute bits (expander job).
