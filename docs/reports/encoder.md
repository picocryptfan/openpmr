# encoder: report

Job encoder, 29 Nov 2026. Brief: `docs/briefs/encoder.md`. No device, no openocd.

## Commits

- Fork `encoder`: `589cf6b9` main encoder on EXTI 4 (PD4, PD5) fed to UHSDR's dial.
- Main `encoder`: `c4d6517` pin check PD4 rule and negtest case (this report's first
  version rode in it, not docs-only); `fb4d59b` docs; this report.

## The check's new rule (`tools/check-pmr171-pins.py`)

PD4 with a `PMR171_FULL_ENC_A` entry: set up only in `Pmr171Keys_EncoderInit`, only as
`in-irq-both up`; never set or reset; read only there and in `Pmr171Keys_EncoderEdge`; a
full MODER store on port D that sets it fails. Without the entry PD4 is a plain TX-side
pin, as before. PB5, PI9 and the rest of `TX_SIDE` unchanged. Limit: pinmap records no
IDR reads (the encoder's two show as none), so the read rule only covers reads it sees.

## Negtest case

`PMR171_FULL_PINS_NEGTEST` sets PD4 up as `out-pp` inside the encoder set-up. The check
prints `PD4 (TX-side, encoder A) set up as out-pp up; only in-irq-both up may`;
`tools/build-uhsdr.sh` now fails the negtest if no `FAIL: PD4` line appears. Result: 3
pin problems, 2 on PA9/PG4, 1 on PD4.

## How the count reaches UHSDR

`UiRotaryFreqEncoderInit` calls `Pmr171Keys_EncoderInit` (PD5 input pull-up, PD4
`GPIO_MODE_IT_RISING_FALLING` pull-up, EXTI 4 at NVIC priority 14). `EXTI4_IRQHandler`
(`stm32h7xx_it.c`, `PMR171_BOARD` only) clears the line and calls
`Pmr171Keys_EncoderEdge`, which reads PD4 and PD5 into `keys_quad_edge`.
`UiDriverEncoderRead(ENCFREQ)` takes `Pmr171Keys_EncoderCount()` in place of `TIM8->CNT`:
whole detents (taken with interrupts masked) times `USE_DETENTED_VALUE` (4), wrapping at
`ENCODER_RANGE`, so one detent is one UHSDR step. Other encoders and upstream unchanged.

## Defaults chosen

- Sign +1: A equal to B counts up, as the stock's comparison. UHSDR has no dial-direction
  setting (only a step-button swap in `freq_step_config`), so none to keep working.
- Two A edges per detent (`ENC_EDGES_PER_DETENT`), a guess: one full cycle per detent.

## What the SWD read would confirm

Turn one detent each way: the stock count's change (1 or 2 edges per detent) and which
sign is clockwise. Also that PD4/PD5 idle high with pull-ups, and EXTICR1 picks port D.

## Checks (main `fb4d59b`, fork `589cf6b9`)

`make -C firmware check test` all pass; panelsim 5/5 scenes; `tools/pinmap/check.py`
pass (84/85). `firmware-pmr171` 37 warnings, layout, EEPROM, pins ok (35 pins, PD4 PD5
added); negtest 37, fails as above; boot 4, pins ok (11); `both` 5 and 40.
Docs: pin-map rows PD4, PD5, the TX-side row split, full-image count 26 to 35 with the
SAI2 and expander bus rows; hardware-reference encoder bullet and SWD line.

## Next

Coordinator: merge `encoder` in both repositories; SWD detent read when device hours and
the owner's OK allow it, then set `ENC_EDGES_PER_DETENT` and the sign.
