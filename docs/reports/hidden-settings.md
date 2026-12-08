# hidden-settings: report

Branch `hidden-settings` (from main 6b6f10b4). Docs and the check script only.

- `docs/hidden-settings.md` (63 lines): held 13 entries (11 store fields, 2 band-scale bits) plus `FLAGS1_TX_OUTSIDE_BANDS`, the SWR trip's 2-10 range and the read-only calibration; removed 25 store fields, 7 flag bits and 2 touch-only bits, plus the dropped menu entries; internal 30 store fields.
- `tools/settings-rows-check.py`: fails when a HELD, FLAG_HELD, NOT_READ, FLAG_NOT_READ, FLAG_TOUCH or INTERNAL entry is not named in backticks in the doc, and when the doc names a store field with a row or a flag bit with a row or an owner that is on none of those lists. `firmware/Makefile` check-rows has a negative for each (an entry removed from a doc copy; `VSWR_PROTECTION_THRESHOLD` added to one).
- `CLAUDE.md`: Docs line gains the file, own commit.
- Checks: `python3 -I tools/settings-rows-check.py` 0 failing; `make -s -C firmware check-rows` all negatives print (rows, bit, held scale bit, stale bit, and the two new).
- Marked not known: the stock's own menu for PA bias; whether this board has the TCXO sensor; the stock's settings we don't offer (nobody made that list); the owner's answers to settings-app §7 questions 2, 4 and 5 and to the SWR trip (not recorded); `TX_POWER_FACTOR_MAX_INTERNAL`'s value (review-3 didn't check it).
- Left out: UHSDR 2 m, 70 cm and 23 cm coupling fields (not on HELD; why not looked at).
- Next: a pass of `docs/stock-firmware.md` against the settings table for the stock's settings we don't offer.
