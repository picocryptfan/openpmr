# expander-rx: the audit's receive levels, the variant read on row 0, and the band path on tuning

Agent: pmr171-dev, Opus high (code that runs on the radio). Call budget 45, hard: about 7 for reading, 24 for code and tests, 6 for builds, the last 8 for the plan, docs and the report. Items are in priority order: if calls run short, the last ones go undone. Written 1 Dec 2026 about 02:40 UTC by the coordinator. Building lane, both repositories.

## Why

Image E (`rx-bd15abe0-mf5fd5f5`) shows our UI and plays sound. `docs/reports/expander-audit.md` found that the board variant is read from the wrong chip (row 6 instead of row 0), that rows 5 and 6 are the receive source latch, which takes a code only on a row 5 strobe, and it proposes receive levels for rows 1-7. Separately, image D's SWD read had rows 3, 4 and 7 (the band path) still at their start-up values after tuning. `panel-diag-run.md` put that down to `Pmr171RfPath_SetFrequency` having no caller, but it is called through `pmr171_rfpath_switch` from `RadioManagement_SetHWFiltersForFrequency` (`drivers/ui/radio_management.c`), so the cause is open.

## Read only

- `docs/reports/expander-audit.md` (whole: the proposed table, the strobe order in item 1, the start-up order in item 3), `docs/reports/panel-diag-run.md` (Cause, Open), `docs/expander-bus.md` (the table).
- `firmware/expander/expander.[ch]`, `firmware/rfpath/rfpath.[ch]` (`rfp_variant_a_from_inputs`, `rfp_target`, `rfp_apply`), `firmware/test/test_expander.c`, `test_rfpath.c`.
- In the fork (`uhsdr/mchf-eclipse/`): `drivers/pmr171/pmr171_rfpath_glue.c`, `pmr171_fm_glue.c` (its variant read), `pmr171_expander_glue.c` (start-up), `drivers/ui/radio_management.c` (`RadioManagement_SetHWFiltersForFrequency` and who calls it).
- The stock's receive copies, local only: `~/Work/pmr171-re/swd/runs/*-tune-*.txt`, the line starting `0x24000b20:`, one per band read.

## What to do

1. **Variant read on row 0:** `Pmr171RfPath_Variant` and the FM glue read row 0's inputs (0x26, bits 6-7) instead of row 6's. Rename `exp6_inputs` and fix the comments in `rfpath.[ch]`. Host test: row 0's input bits give each A, and row 6's outputs no longer matter.
2. **Receive levels and the latch strobe:** `expander_startup` outputs for rows 1-7 as in the audit's proposed table. After row 6 is written, start-up pulses row 5 bit 14 low then high, then bit 10 low then high, in the stock's order and with its short wait, so the latches take the receive codes. Row 3: bit 11 goes high with or before bit 10, never a falling edge of 11 while 10 is high. The `tx_side` masks stay as they are; their comments say what each bit is (the audit's item 4), and the pulse must not open a run-time path for those bits outside start-up. Host test: the simulated bus sees the writes in this order and ends at the proposed outputs.
3. **Band path on tuning:** find with evidence why rows 3, 4 and 7 stayed at start-up after tuning on image D: the variant (A read as 2 from row 6), `rfp_target`'s result, `rfp_apply`, or `RadioManagement_SetHWFiltersForFrequency` not being reached on a tune. Fix it. Then compare our targets for rows 3, 4 and 7 with the stock's reads at every band in the run files: a table in the report of band, row, ours, the stock's, same or not. Name each difference; fix the ones the evidence settles, and list the rest.
4. **Image F:** `tools/build-uhsdr.sh firmware-pmr171-rx`, copied to `build/flash/rx-<fork short sha>-m<main short sha>.elf` in the main checkout.
5. **Plan** in `docs/device-runs.md`, after panel-diag: image F, steps as image E's (the stock checks first, each flash needs the owner's OK in the thread). The owner tunes 3.7 MHz LSB, 7.1 LSB, 14.074 USB and 28.5 USB, and says whether signals get louder against image E; the `expanders` read at each, compared with the stock's reads from item 3. No key-up.
6. **If calls remain, findings only:** why image D's screen showed 186.370.500 "Gen" beside Bnd80m, and what raises "DSP ERROR" and TCXO "SENSOR!" (by function name in the fork). One line each in the report, with what would fix it.
7. **Report** `docs/reports/expander-rx.md`, at most 40 lines: each item with its commits and tests, the comparison table, the warnings, the image name, Next. One line in `docs/findings.md`.

## Leave alone

No device calls. No TX path, `firmware/txpolicy/`, the `tx_side` masks' values, config ids, the panel or UI code. Never write the serial EEPROM or flash sectors 0, 14 or 15. Commit nothing from `vendor/` or `swd/`, and from the run files only the expander levels the comparison needs.

## Checks

On the final commits: `make -C firmware check test`; `~/Work/.venv/bin/python -m pytest -q tools/swd`; `tools/build-uhsdr.sh firmware-pmr171`, then `firmware-pmr171-rx`, one at a time, each after `p=$(pgrep -o -f '^[^ ]*bash [^ ]*build-uhsdr\.sh') && timeout 1500 tail --pid=$p -f /dev/null`. Warnings stay 37 and 37, or the report names each new one; the layout, EEPROM, pin and bool-order checks pass.

## Done when

Branch `expander-rx` is pushed in both repositories with the checks passing, and image F is in `build/flash/` (the worktrees and base commits are in the start message). Hand back at most 8 lines.
