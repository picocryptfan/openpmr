# swd-verify: report

Brief `docs/briefs/swd-verify.md`. Branch `swd-verify`, from master 183036c. No device, no probe: the stand-in only.

1. Row `verify-protected` (`tools/swd/run.py`): sectors 0, 14, 15 dumped in one read session (`init`, three `dump_image`, `shutdown`, all `READ_FORMS`), each hashed against the same range of the backup; sector 14 may equal the newest `save-store` copy. A flash row (level 0) with `load_backup`'s recorded-hash guard. Exit 0 all match, 3 a difference, 1 a short or failed read, 2 refused. Tests in `tools/swd/test_run.py` (6): `test_verify_protected_all_match`, `_sector0_differs`, `_sector14_equals_saved_copy`, `_short_read`, `_refused_at_level1`, `_backup_hash_guard`; each checks every command sent is a read (`only_reads`). `--write` on it is ignored, as on every read row today (nothing written; tested).
2. `tools/swd/relay-compare.py STOCK_RECORD OURS_RECORD`: from the tune record's `exp 3`/`exp 4` lines and the diag record's `expanders: ... outputs` and `band path: ... at N Hz` lines, the nine B8 fields side by side, same or DIFFERS; exit 0 same, 3 differs, 2 a missing line or frequencies more than 1 % apart (the label read as MHz, `7-1` = 7.1). Both records hold the fields today, the diag one only from an image with `pmr171_expanders` and `pmr171_rfpath_diag`. Assumption: our output word has pin n at bit n, the stock's half-word layout stays the guess `tune` flags. Test `tools/swd/test_relay_compare.py` (11, made-up values; our lines made by `run.band_lines`).
3. Serial EEPROM for A8, the options:
   - a. `save-poll` on the stock at A0 and again after each return to the stock (A4-A6), hashes compared. Wrong: it sees the stock's RAM copy, not the chip; a save writes settings to the chip, so a changed setting reads as a difference; no check while our image runs.
   - b. Our image reads the chip at boot with a read-only I2C path and keeps a hash in a diag symbol (`symbol` row). Wrong: a driver bug could address the wrong device or, if it ever held a write path, touch the calibration; it checks only our legs and needs a fork change.
   - c. A clip-on reader on the chip, radio off. Wrong: powers part of the board from the reader, bus contention with the MCU; hands-on hardware.
   - Recommendation: a. now (it exists), settings left untouched between the reads; b. as a fork brief later, read-only by construction (no write function linked), for the legs on our image.
4. Docs: `docs/device-runs.md` row table gains `verify-protected`; `docs/test-record.md` A0 and A8 use it (sector 0's "to build" done; the EEPROM read stays to build).

Tests: see the commits below. Next: nothing in this brief left; b. needs its own brief.
