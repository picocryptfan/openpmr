# link-keys: report

Brief `docs/briefs/link-keys.md`. Branch `link-keys` in both repositories.

1. ENCODER steps: in progress.
2. KEY_DONE after the key: not started.
3. `symbol --offset --words` (tools/swd/run.py): done, commit in the line below this list. `--offset` (bytes, a multiple of 4, inside the symbol) and `--words` (1 to 1024, not past the symbol's end; 64 stays the default). Cap 1024 words (4 KiB): two reads of it stay a short openocd run. Tests: `test_symbol_*` (8), each of 4 mutants fails at least one.

Next: item 1 (fork `pmr171_keys_glue.c` split of link turns, `ui_driver.c` taking them step for step, `rfp_tune_steps` with a host test in `firmware/test/test_tune.c`).
