# expander-rx: receive levels, the variant read on row 0, the band path on tuning

Brief `docs/briefs/expander-rx.md`. Main `expander-rx` 59d5f89 (code), fork `expander-rx` 9bcb76be (glue). No device calls.

## 1. Variant read on row 0 (main 59d5f89, fork 9bcb76be)
- `rfp_variant_a_read` (rfpath.c) reads row 0's inputs (0x26, `RFP_EXP_VARIANT`) and maps bits 6-7; `exp6_inputs` renamed `row0_inputs`, rfpath.h comments fixed. Both glues (rfpath, FM) call it.
- Test (`test_expander`, new): row 0 inputs 0x00, 0x40, 0x80, 0xC0 give A 2, 3, 1, unknown, with row 6's pins and outputs at either level; row 0 not answering gives `RFP_IO`.

## 2. Receive levels and the latch strobe (59d5f89)
- `expander_startup` rows 1-7 as the audit's proposed table; comments per row say what each bit is (audit item 4). `tx_side` values unchanged.
- `expander_start`, after row 6: row 5 bit 14 low, wait, high, then bit 10 low, wait, high, written directly (`latch_pulses`), each ending high even after a failed write. A failed pulse marks row 5 failed. `expander_set` still refuses bits 10 and 14.
- Row 3: 0x0C00 in one output word, before its direction write, so bits 10 and 11 rise together.
- Test: the simulated bus log has the pulses after row 6 in that order; every row ends at the proposed output; bits 14 and 10 refused at run time. `simbus.h` counts a strobe low apart from TX glitches; the fuzz allows at most 2 per start-up, glitches stay 0.
- Tests changed to the new levels, same meaning: `test_expander` (row 2 base 0x1840; rows 1, 5, 6 TX-side bits refused going low, as they now rest high) and `test_fmchip` lines 244-245 (the same).
- Default chosen: the wait is 8 bus half-bit delays (`EXP_STROBE_WAIT`); the stock's `0x0805cbf4` length is not traced. The bits 4-7 latch (row 6 bit 13 select) is not pulsed, as the brief says.

## 3. Band path on tuning (fork 9bcb76be)
- Shadow-d (`pmr171_expanders` at 0x24016518): rows 3, 4, 7 at 0x0000, 0x0000, 0x0003, start-up. Had `rfp_apply` run once, its first write moves row 3 (a coil code with bits 10, 11), and row 7 loses bits 0-1. So it never ran with a variant.
- Ruled out: `RadioManagement_SetHWFiltersForFrequency` runs on every receive tune that moves `ts.tune_freq` (radio_management.c, in `RadioManagement_ChangeFrequency`; the `would_switch` guard is inside the TX branch). A as 2 from row 6 is not it: A 2 is the stock's own (its row 7 patterns are the A 2-3 table) and gives valid targets. The model is 6 by default; the PMR-171 config store formats foreign pages, so the stock's sectors can't feed it a bad model.
- Left: the old glue kept a failed variant read as "unknown" for the whole run (`rfpath_ready = 2`), so one failed read stopped rows 3, 4 (`Pmr171RfPath_Exp4Rx`) and 7 for good; or the caller never ran. Confidence medium: image D has no read of `rfpath_ready`.
- Fix: a failed read is retried at the next call; `rfp_init` moved to `Pmr171RfPath_Init`. `pmr171_rfpath_diag` (calls, variant_fails, last_apply, last_hz) settles it in image F's SWD read.

Ours (A 2, model 6, from start-up, the run's order) against the stock's run files, output bits:
| Band | Row 3 ours/stock | Row 4 ours/stock | Row 7 ours/stock |
|---|---|---|---|
| 7.1 | 1c00 / 1c00 same | 1280 / 1280 same | 08d0 / 08d0 same |
| 70 | 5c00 / 5c00 same | 1480 / 1c80 differ | 09d1 / 09d1 same |
| 145 (and 145 FM) | 5c04 / 5c04 same | 148c / 1c8c differ | 0b4a / 1b4a differ |
| 435 | 5c04 / 5c04 same | 1488 / 1c88 differ | 0b2a / 1b2a differ |
| 1296 | 5c04 / 5c04 same | 1484 / 1c84 differ | 0840 / 1840 differ |
| 1296-b | 5c04 / 0c04 differ | 1484 / 1484 same | 0840 / 0840 same |
- Differences, none fixed (the evidence doesn't settle them): row 4 bit 11 high in the stock at 70 MHz and up; row 7 bit 12 high at 145 MHz and up; both low in the 1296-b read, where row 3's coil code is 0, so 1296-b is another state (mode or source) not yet traced.

## 4. Image F
- `build/flash/rx-23726726-me684ac0.elf` (SHA-256 starts fa4014082c67bf78), built by the coordinator on the merge result (master `e684ac0`, fork `23726726`).

## Checks
- `make -C firmware check test` on 59d5f89: exit 0. On the merge result: `make -C firmware check test` exit 0; `pytest tools/swd` 168 passed; `firmware-pmr171` and `firmware-pmr171-rx` rc 0, 37 and 37 warnings, flash guard, EEPROM, pin and bool-order checks pass.

## Not done
- Item 6 (186.370.500 "Gen", DSP ERROR, TCXO SENSOR!): out of calls.

## Next
1. Flash image F (`docs/device-runs.md`, expander-rx), read `pmr171_rfpath_diag` and the `expanders` at each band.
2. Trace row 4 bit 11 and row 7 bit 12 (the stock's writers at 70 MHz and up), and what 1296-b was.
