# radio-check-10 report (11 Dec 2026, from 02:00 UTC, receive only)

Brief `docs/briefs/radio-check-10.md`. ELF merge23-e5d223f8 (master 9662b595, fork e5d223f8). Script `rc10.py` (on rc5.py, rc5lib.py of radio-check-9, paths changed); evidence `r<n>*.json`, `sym-*`, `sc-*` in `$CLAUDE_JOB_DIR/tmp/rc10/` (not committed). Modes: link STATE 0 LSB, 1 USB; UHSDR `dmod_mode` and `vfo[]` 0 USB, 1 LSB. `vfo[]` is VFO A.

1. **Install**: PASS. No `openocd`, port free; `flash-boot-test --write` rc 0, sectors 1-9 read back ok; `pmr171_calib_imported` 1; `diag` "problems: none"; `store-check` valid (layout 3). Before: STATE 3 503 000 LSB; after: STATE 3 503 000 LSB, `tune_new` 3 503 000, `ts.band` `bi_80m_r2`; every A memory the same before and after (80 m 3 503 000 LSB, 60 m 5 253 000, 40 m 7 003 000 LSB, 20 m 14 003 000 USB). The before-install SWD reads used merge 23's ELF addresses on merge 22, so their `ts.band` and `st` values are not valid; the `vfo[]` words matched after.

## Next
Rows 2-6 of the brief, script `rc10.py r2` onwards.
