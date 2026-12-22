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
1. Done in the stock-wire section below.
2. Done there too: V3.7.7 is in `KNOWN`, `checkKnown` caps each entry by its model's row.
3. TBR-119 and Q900 entries and rows once their model ids are known.

## Checks on `cc5413f3`
`test_fwwriter` 628 checks, 0 failed; `test_fwprog` 203, 0 failed; `test_serupd` pass (both use the writer's header). `node --test` stockimage, stockrestore, serial-update, dfu: 83 of 83. Firmware build: queued in the coordinator's build queue, result not known at hand-back. Not run: the full host suite and the web suite (the merge-check queue).

## Docs made out of date
`docs/reports/revert-stock.md` points 2 and 3 (the list ships empty; no stock mode in the writer), and `docs/serial-update.md`'s guard line once Next 1 lands.

## Stock wire (22 Dec 2026, #331's Next 1 and 2)
- `1b94156a`. Wire: UPDATE_BEGIN's flags byte (sent only when set; bit 0 stock; a stock size to sector 11's end), UPDATE_CHUNK to sector 11's end, in C, Python, JS and the vectors. Running firmware: `fw_begin_t.stock`; `su_begin_why` takes a stock BEGIN only for `fw_check_stock` and a file on `fw_stock_known` (the three PMR-171 files by padded size and SHA-256); on the notice's end `Pmr171Update_SerialGo` calls `su_stock_erase` (the checks again, then the row's store 10-13 through `Flash_Erase` and its guard, stopping at a failed erase, reason 7) before the handoff; `fw_handoff_t` version 2 with `stock`. Writer: `fwprog_main.c` starts with `fwp_start_stock` on a stock handoff; its flash driver checks `fw_hw_sector_ok` and `fw_hw_range_ok` (never 0 or 12-15; 1-9, or 1 to the row's last in stock mode); a link's stock BEGIN is taken only after a stock handoff and for the same size and SHA-256. App: `begin` sends the flag; `checkImage(bytes, end)`; `stockEnd(model)`; V3.7.7 listed.
- A cut stock write, from the code: with power on, the writer keeps running (`fwprog_main.c` loops until done); the app's HELLO and the same stock BEGIN are taken again (`fwp_rx`), the erase runs again and the chunks follow (test_fwprog's `t_stock` cuts the link at chunk 690 and finishes). With power lost, word 0 is still blank (written last), so the stock bootloader in sector 0, never written, switches the radio off at power-on; the USB stick (FW-NEW.bin, the maker's own file) or holding BAND reaches its updater (`docs/serial-update.md` §2 table).
- Tests: test_serupd `t_stock` (the flag, the list, one bit off, the floor and TX, the handoff field, the erase order 10-13, nothing erased for an unknown file, no flag, no row or a bad stack pointer, a failed erase stops); test_fwprog `t_stock` (the reach before and after the stock start, a link's stock BEGIN refused with no stock handoff and for another file, 10-11 erased before data, the cut and the second BEGIN, 1-11 written, 0 and 12-15 untouched); test_oproto's flag checks; stockimage's sector 11 test. Failing before: none of them builds or runs on `1eee6efc` (no `fwp_start_stock`, `fw_stock_known`, `su_stock_erase`, `stock`, `flags`, `stockEnd`).
- Tests changed with the protocol, for review: test_oproto.c's "UPDATE_CHUNK: past sector 9" now expects the encode to pass, with new checks at sector 11's end; the vector `update_chunk_past_9` became `update_chunk_past_11`; the web vector counts (130 to 132, 155 to 158); the shipped-list test lists V3.7.7.
- Limits: an erase failing after 10-11 are erased leaves OpenPMR running with its settings in RAM only (refused, 7); V3.7.7 is recognised only as the whole file (a 1-9 copy or a 2 MB read is cut to sector 9); FLASH_READ, UPDATE_GET and UPDATE_STATE's held bits still cover 1-9; serial-update.js's flag has no test of its own (the codec's vectors cover the byte).
- Checks on `1b94156a`: see the hand-back line in #331. Firmware build: queued in the coordinator's queue.
- Docs: `docs/protocol.md` (the flag), `docs/serial-update.md` (stock mode); `docs/reports/revert-stock.md` points 2 and 3 are out of date.
