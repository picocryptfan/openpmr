# radio-check-14 report (11 Dec 2026, from 15:31 UTC, receive only)

ELF merge27-4e74f415 (master e44b0ebd, fork 4e74f415). Script `$CLAUDE_JOB_DIR/tmp/rc14/rc14.py` (on rc13's rc12/rc11/rc5/rc5lib, paths moved to rc14; tools from this branch's HEAD). Evidence `rc14/r1-row.json`, `r1-end.json`, `r2.json` to `r5.json` (not committed).

1. **Install**: PASS. `openocd` none, port free; `flash-boot-test --write` rc 0, sectors 1-7 and 8-9 (+0x3e9cb) read back ok (3.19 V, RDP 0, IWDG1_SW 1, SWAP_BANK 0). `pmr171_calib_imported` 1; `diag` "problems: none"; `store-check` valid (layout 3); speaker volume `ts`+8 (offset checked with gdb on this ELF) 0; `enable_ptt_rts` 0.

Next: row 2 (linked view).
