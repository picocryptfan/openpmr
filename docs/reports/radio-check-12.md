# radio-check-12 report (11 Dec 2026, receive only)

In progress. ELF merge25-cf181bcc (master 17b9e87d, fork cf181bcc). Script `$CLAUDE_JOB_DIR/tmp/rc12/rc12.py` (on rc11.py, rc5.py, rc5lib.py; tools from this branch's base 4b0c4d3e in `rc12/tree`; settings-read from the settings-check worktree). Evidence `rc12/*.json`, not committed.

4. **Hamlib, host harness** (`firmware/build/catsim`, rigctl 4.7.2 -m 40001, one fresh rigctl per command): every rigctl sends six 0x0B reads at open, nothing at close; `F 14230000` adds `09 00d921f0 00d6c090` (A, and B from the 0x0B read), `M USB 0` adds `0a 00 ff` (B's mode 0xFF, a cache miss), `m` and `f` only 0x0B. Nothing outside 0x09, 0x0A, 0x0B.

Next: rows 1-5 on the radio (`rc12.py r1` .. `r5`).
