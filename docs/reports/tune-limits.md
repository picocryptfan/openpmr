# tune-limits: the whole receive range on the dial, TX still bounded

Running record. Brief `docs/briefs/tune-limits.md`.

## Findings

- Stock dial clamp (static trace of the SWD backup with `tools/stock-ana.sh`): helper `0x0804d6d2` is an unsigned clamp (value, lo, hi). Four call sites (in `0x08051f50`, `0x08055262` twice, `0x08055812`) pass lo = 100000 and hi = 2000000000 (literal-pool loads, the only xrefs of 2000000000). So the stock dial runs 100 kHz-2 GHz, both ends kept. No model byte read beside the sites. High for the range; medium for "no model dependence".
- Matches the manual's receive 100 kHz-2 GHz (`docs/stock-firmware.md`, p. 3).
- The PLL plan runs to 2400 MHz (`docs/reports/spi4-pll.md`), the receive filter tables start at 0 Hz: both cover the range.

## Done

- Here: `firmware/rfpath/rfp_tune.c/.h` (table keyed by model 0-7 and variant A, any-A rows; unknown keys get the range every row covers), `test/test_tune.c`.

## Next

Fork: oscillator limits from the table under `PMR171_BOARD`, dial clamp, encoder step, general-coverage band.
