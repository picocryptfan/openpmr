# power-limit: report

Brief: `docs/briefs/power-limit.md`. Branch `power-limit` in both repositories.

## Item 1, the watt limit
- Core: `firmware/txprotect` gains `TXPR_WATT_HIGH` (txpr_reason_t 15, PTT_STATE third byte 47), inputs `fwd_w`, `watt_on`, `watt_w[2]`; the count is the SWR trip's (`swr_trip_count`, 25 results in a row), counted on each meter result (`swr_new`), during the scan and tune too. NaN counts as over. On with a limit outside 1-50 W refuses key-up as `TXPR_BAD_SETTING`. Message in two lines of at most 32: `TX OFF: 24.3 W OVER 21 W HF` / `LOWER POWER OR WATT LIMIT OFF`.
- `firmware/txrefuse`: `TXR_WATT_HIGH`, wire 47, text "TX off: over the watt limit".
- Tests: `test_watt` in `firmware/test/test_txprotect.c`; test_txrefuse's 47 check; web `oproto.test.js` 47 text.

## Next
- Glue in the fork (settings, store ids, the meters feed, the screen's two lines, the link's PTT_STATE), then item 2.
