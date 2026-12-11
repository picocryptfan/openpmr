# radio-check-10 report (11 Dec 2026, from 02:00 UTC, receive only)

Brief `docs/briefs/radio-check-10.md`. ELF merge23-e5d223f8 (master 9662b595, fork e5d223f8). Script `rc10.py` (on rc5.py, rc5lib.py of radio-check-9, paths changed); evidence `r<n>*.json`, `sym-*`, `sc-*` in `$CLAUDE_JOB_DIR/tmp/rc10/` (not committed). Modes: link STATE 0 LSB, 1 USB; UHSDR `dmod_mode` and `vfo[]` 0 USB, 1 LSB. `vfo[]` is VFO A.

1. **Install**: PASS. No `openocd`, port free; `flash-boot-test --write` rc 0, sectors 1-9 read back ok; `pmr171_calib_imported` 1; `diag` "problems: none"; `store-check` valid (layout 3). Before: STATE 3 503 000 LSB; after: STATE 3 503 000 LSB, `tune_new` 3 503 000, `ts.band` `bi_80m_r2`; every A memory the same before and after (80 m 3 503 000 LSB, 60 m 5 253 000, 40 m 7 003 000 LSB, 20 m 14 003 000 USB). The before-install SWD reads used merge 23's ELF addresses on merge 22, so their `ts.band` and `st` values are not valid; the `vfo[]` words matched after.
2. **Jumps keep the mode**: PASS. STATE_SET 7 123 000 USB (from 80 m), saved (0 -> 1, 12 s): `ts.band` `bi_40m_r2_3`, 40 m 7 123 000 USB. STATE_SET 14 360 000, no mode: `ts.band` `bi_20m_all`, STATE USB, `dmod_mode` 0 (USB) at once; after the save (3 -> 4, 12 s) 20 m 14 360 000 USB, 40 m 7 123 000 (its last 40 m dial), 80 m 3 503 000 LSB. STATE_SET 7 123 000 with LSB from 20 m USB: `bi_40m_r2_3`, STATE LSB, `dmod_mode` 1 (the carried mode). STATE_SET 3 503 000 LSB, saved (5 -> 6): `bi_80m_r2`. CAT 0x09 A = B = 14 230 000 (reply `0b0900d921f000d921f0dcf0`): `bi_20m_all`, `tune_new` 14 230 000, STATE LSB, `dmod_mode` 1; after the save (7 -> 8, 12 s) 20 m 14 230 000 LSB, 80 m 3 503 000 LSB.

## Next
Rows 2-6 of the brief, script `rc10.py r2` onwards.
