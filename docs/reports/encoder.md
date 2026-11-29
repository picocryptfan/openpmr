# encoder: report

Job encoder, 29 Nov 2026. Brief: `docs/briefs/encoder.md`. Running record.

## Commits

- Fork `encoder`: the encoder on EXTI 4 fed to UHSDR's dial (see Done).
- Main `encoder`: the pin check's PD4 rule and the negtest case.

## Done (code written, builds not yet run)

- Check: PD4 with a `PMR171_FULL_ENC_A` entry may be set up only in
  `Pmr171Keys_EncoderInit`, only as `in-irq-both up`; read only there and in
  `Pmr171Keys_EncoderEdge`; never set or reset; a full MODER store setting it fails.
  Without the entry it stays a plain TX-side pin. PB5, PI9 unchanged.
- Negtest: `PMR171_FULL_PINS_NEGTEST` sets PD4 up as `out-pp` in the encoder set-up;
  `tools/build-uhsdr.sh` now fails the negtest unless a `FAIL: PD4` line is printed.

## Next

Run `tools/build-uhsdr.sh firmware-pmr171`, then negtest, boot, both; then the docs.
