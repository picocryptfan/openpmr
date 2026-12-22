# Stock answers: the known list and the writer's stock mode

The owner's answers 46-49 on #290 (22 Dec 2026). Based on #291's head `12abf367`, which Aram approved at 08:46 UTC that day. Needs Aram's review of the writer.

## Found
- The maker's files kept locally (the open-source checkout has no `vendor/`): PMR-171 V3.7.6, 1,134,380 bytes (two copies, one hash); PMR-171 V3.7.2, 1,127,552 bytes (the stick's file of an early unit, by its version string); PMR-171 V3.7.7, 1,369,200 bytes; TBR-119, 1,134,380 bytes, and Q900, 1,134,372 bytes (both read V3.7.6). Other releases: none kept here; which others exist is not known.
- Model ids: only the PMR-171's is known (6, `pmr171_rfpath_glue.h`). The TBR-119's and Q900's are unset, so neither gets a list entry or a layout row.
- No flash layout table keyed by model existed. The writer now has one.

## Done
- `c6bc92c2`, the writer (`firmware/fwwriter/`): `fw_begin_stock` and `fw_check_stock` (the model stated, this radio's and in the table; the image up to the row's last sector); `fw_layout(model)`, one row: PMR-171, stock to sector 11, store 10-13; the stock guard `fw_stock_sector` and `fw_stock_range` (1 to the row's last; a row outside 9-11 reaches nothing; never 0 or 12-15). `fw_flash_erase` and `fw_flash_program` pick the guard by mode. The erase list runs to the row's last sector, with the store's sectors inside that reach (10-11) erased whatever they hold, before any chunk. OpenPMR mode keeps `fw_begin`, `fw_check_image` and the 1-9 guard as they were.
- `test_stock_mode`: the row; the stock guard for sectors 0-15, ranges, wrap and empty; rows past 11, below 9 and none reach nothing; OpenPMR mode refuses the V3.7.7 size and stays at 9; stock refuses a model not stated, another model, a radio with no row, past 11 and under the floor, erasing nothing; a file to sector 9 leaves 10-11 blank before the first chunk; a V3.7.7-sized file lands in 1-11, sector 1 erased first; 0 and 12-15 untouched; a later OpenPMR BEGIN goes back to 1-9. Failing before: it doesn't build on `12abf367` (no `fw_begin_stock`, `fw_layout`).
- `cc5413f3`, the app (`web/stockimage.js`): `KNOWN` lists the PMR-171's V3.7.6 and V3.7.2 by size and SHA-256 (model 6). V3.7.7 stays out: the app's path still ends at sector 9 (Next 1). Tests: the shipped list (fails on `12abf367`, whose list is empty); an unknown file refused with any option and no override in the API, a known one taken (passes on `12abf367` too: that refusal was already there).

## Not done
1. The channel store (12-13) isn't erased yet: the writer may not reach it. The running OpenPMR would erase 10-13 through its store guard before the handoff. That needs a stock flag in UPDATE_BEGIN (`firmware/oproto`, `vectors.json`, `web/oproto.js`, `serial-update.js`), the app's check (`su_begin_why` to `fw_check_stock`), `fw_handoff_t` version 2 with the flag, and `fwprog_main.c` calling `fw_begin_stock` with its hardware guard by mode. Until then the radio's writer stays at 1-9 and stock mode runs only in host tests.
2. V3.7.7 in `KNOWN` after 1 (`checkKnown`'s size cap by the model's row).
3. TBR-119 and Q900 entries and rows once their model ids are known.

## Checks on `cc5413f3`
`test_fwwriter` 628 checks, 0 failed; `test_fwprog` 203, 0 failed; `test_serupd` pass (both use the writer's header). `node --test` stockimage, stockrestore, serial-update, dfu: 83 of 83. Firmware build: queued in the coordinator's build queue, result not known at hand-back. Not run: the full host suite and the web suite (the merge-check queue).

## Docs made out of date
`docs/reports/revert-stock.md` points 2 and 3 (the list ships empty; no stock mode in the writer), and `docs/serial-update.md`'s guard line once Next 1 lands.
