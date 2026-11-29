# encoder: report

Job encoder, 29 Nov 2026. Brief: `docs/briefs/encoder.md`. No device, no openocd.

## Commits

- Fork `encoder`: `589cf6b9` main encoder on EXTI 4 (PD4, PD5) fed to UHSDR's dial.
- Main `encoder`: `c4d6517` pin check rule and negtest (this report's first version rode
  in it, not docs-only); `fb4d59b` docs; this report.

## Check rule and negtest

- PD4 with a `PMR171_FULL_ENC_A` entry: set up only in `Pmr171Keys_EncoderInit`, only as
  `in-irq-both up`; never set or reset; read only there and in `Pmr171Keys_EncoderEdge`; a
  full port D MODER store setting it fails. Without the entry it stays plain TX-side. PB5,
  PI9 unchanged. Limit: pinmap records no IDR reads, so the read rule covers only reads it sees.
- Negtest: `PMR171_FULL_PINS_NEGTEST` sets PD4 up as `out-pp` in the encoder set-up; the
  check prints `PD4 (TX-side, encoder A) set up as out-pp up; only in-irq-both up may`.
  `tools/build-uhsdr.sh` fails the negtest without a `FAIL: PD4` line. Result: 3 problems,
  2 on PA9/PG4, 1 on PD4.

## How the count reaches UHSDR

`UiRotaryFreqEncoderInit` calls `Pmr171Keys_EncoderInit` (PD5 input pull-up, PD4 EXTI both
edges pull-up, NVIC priority 14). `EXTI4_IRQHandler` (`PMR171_BOARD` only) clears the line
and calls `Pmr171Keys_EncoderEdge`, reading PD4, PD5 into `keys_quad_edge`.
`UiDriverEncoderRead(ENCFREQ)` takes `Pmr171Keys_EncoderCount()` in place of `TIM8->CNT`:
whole detents (interrupts masked) times `USE_DETENTED_VALUE` (4), wrapping at
`ENCODER_RANGE`: one detent, one UHSDR step. Upstream targets unchanged.

Defaults: sign +1 (A equal to B counts up, as the stock); two A edges per detent, a guess.
UHSDR has no dial-direction setting (`freq_step_config` only swaps the step buttons).

## SWD read would confirm

One detent each way: the stock count's change (1 or 2 edges) and which sign is clockwise.

## Checks (main `fb4d59b`, fork `589cf6b9`)

firmware check test pass; panelsim 5/5; pinmap check pass (84/85). `firmware-pmr171` 37
warnings, layout, EEPROM, pins ok (35 pins); negtest 37, fails as above; boot 4, pins ok;
`both` 5 and 40. Docs: pin-map PD4, PD5, TX-side row split, full-image count 26 to 35 with
SAI2 and bus rows; hardware-reference encoder bullet and SWD line.

## Next

Coordinator: merge `encoder` in both repositories; then the SWD detent read (owner's OK
and device hours) to set `ENC_EDGES_PER_DETENT` and the sign.
