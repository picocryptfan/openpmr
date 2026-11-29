# exp4-pins: report

Running record. Brief: `docs/briefs/exp4-pins.md`.

## Findings
- Brief vs code: pinmap already resolved the `Pmr171Bk_BusFree` read (inlined into `Pmr171Bk_Send`, `ldr [GPIOD,#0x10]; lsls #24`) to PD7 on the base ELF. PG4 is a different read: `UiLcdHy28_TouchscreenDetectPress`, the OVI40 touch IRQ (`TP_IRQ`, GPIOG pin 4, `HAL_GPIO_ReadPin` inlined). The pin-pointers report named the wrong function. High (traced on `build/uhsdr/fw-i40h7-pmr171.elf`).
- A real miss: the pin was looked for only in the next 4 instructions and stopped at any branch, so encoder B (PD5) in `Pmr171Keys_EncoderEdge` was not recorded (its UBFX is 8 instructions on, past a `beq`).

## Done
- pinmap: IDR read pin looked for in 12 instructions on the fall-through path, up to an unconditional branch or a write to the register. `tools/pinmap/check.py` gains 3 IDR cases on the full ELF (PD7 in `Pmr171Bk_Send`, PD4 and PD5 in `Pmr171Keys_EncoderEdge`); before the fix, PD5 failed.

## Next
- rfp_exp4 pins 2-3 from 60 MHz up; then the `+0x1f` setting trace; then docs; then builds.
