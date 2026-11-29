# rx-config: the stock's receive levels, labels and BW key on UHSDR's settings

Running record. Brief: `docs/briefs/rx-config.md`. Branch `rx-config` here and in the fork (from `pmr171` at `92390809`; here from `10c519a`). No device.

## Done
- Item 1, `firmware/rxpanel` (new): the 12 controls' range, step, default, wrap, display and CAT offset and clamp, one row for every model (the PMR-171's, `stand_in` set). `firmware/cat` now passes 0x0D, 0x0E, 0x11-0x17 and 0x1E-0x20 through as the wire byte; 0x29 (RIT) is d0 - 60 as 0x2A is. Tests: `test_rxpanel` (new, so it fails without the module); `test_cat` line 180 now expects the wire byte 40, not 30 (the brief's change), plus 7 new checks.

## Defaults chosen
- CAT 0x13 with B: the CAT clamp 0-100, then B's 0-48. CAT 0x14 and 0x16 clamp to the panel's range after the offset (the stock's clamp is not stated). CAT 0x20 (peak): d x 250 Hz, clamped 200-5000, a guess (the stock's scale not read). NR steps 5 everywhere (the "10 at the ends" left out). SVOL 0-30 (the stock's own max setting, 8-30, not kept).

## Brief against the code
- A/B's pins: exp4-setting's step drives expander 4 pins 15 and 8 high for B, but `rfp_exp4.h` keeps pins 15 and 8 out of every mask (exp4-range: high in transmit). Following the code: A/B is saved and narrows RFG; no pin moves.

## Next
Item 1 committed; next the fork's new config ids (486 on), then the glue.
