# diag-problems report

Branch `diag-problems`. Done.

- 33b2e08: `diag` ends with `problems: none` or `problems: <name value>; ...`; `--since FILE` adds `| since FILE: <name> rose a -> b; <name> new`. Cut by the 20-line cap never: the line is appended after the cap.
- 3232af8: tests fixed (a test bug on "none"), `--since` ignores missing-symbol entries (they come from the ELF, not the earlier file's text).
- Fields that count (one table, `PROBLEM_FIELDS` in `tools/swd/run.py`): SPI2 failures, SPI2 error code, expander failed mask, panel reset I2C stalls and failed writes, panel read-back SPI2 failure, band path variant reads failed, FM moves refused, last apply not OK, store error state 0x05, Flash_Init failed, last save failed, store failure, store state read missing, no magic, a failed read (`error:`), `refused:`, and an optional symbol missing from the ELF (`OPTIONAL_SYMS`).
- `--since` reads the earlier record's lines after its last `== summary`; only `diag` takes it.
- Tests: test_problems_none, one_counter, several, missing_read_and_symbol, since, test_diag_ends_with_problems_line (through the rig). 

- a1032a9: `--since` on any row but `diag` is refused (the check was after an early return). Full suite on a1032a9: 182 passed in 410 s (it takes about 7 minutes).

Next: nothing.
