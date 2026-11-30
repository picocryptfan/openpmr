# save-store report

Branch `save-store`. Code commit "swd: save-store row, verify-store accepts the saved sector 14 copy", docs commit "Docs: save-store row, verify-store sector 14 copy". Tests ran on 55a9e9e (the final code and docs).

## Done

- `tools/swd/run.py`: row `save-store`. Reads sector 14 (`0x081C0000`, 0x20000 bytes) twice in one openocd session, no halt, no write. Exit 3 and nothing saved if the reads differ. Otherwise writes `store-<UTC stamp>/sector14.bin` and `sector14.bin.sha256` under `--store-dir` (new option, default `~/Work/pmr171-re/swd`). Refuses (exit 2) if the folder exists, checked before any probe call. Summary and record carry the first 16 hex digits and the path only. Nothing is written under the repository. Needs RDP level 0 like the other flash rows; doesn't need the backup.
- `verify-store`: sector 14 only, a difference from the backup passes when the sector equals the newest `store-*/sector14.bin` (newest by stamp, must be 0x20000 bytes). The line reads "sector 14: differs from the backup, matches the saved copy store-<stamp>". Other sectors still must match the backup.
- `docs/device-runs.md`: the `save-store` row and the changed `verify-store` row.

## Tests (stand-in, no probe)

- `test_save_store`: saved bytes and hash file, 16 digits only in the summary, the full hash not in the record, the commands are init, two dump_image of 0x081c0000, shutdown, no forbidden commands, flash unchanged.
- `test_save_store_refusals`: level 1 refused, nothing saved; read error gives exit 1, nothing saved.
- `test_verify_store_matches_saved_copy`: fails before a copy, passes after, fails again when the store changes, still fails when another sector differs.
- Not covered: the two-reads-differ exit 3 and the folder-exists refusal (the stand-in can't change a read between two dumps; the stamp has 1 s resolution). Both are plain code paths.

## Checks on 55a9e9e

- `pytest -q tools/swd`: 78 passed (one earlier run had my own test bug, a duplicate env key, fixed before the commit).
- `pmr171` pytest: 32 passed.
- `run.py save-store --help` with no probe: prints usage, lists save-store and --store-dir.

## Next

The owner runs `run.py save-store` on the radio (a runner call, owner at the radio), then `verify-store` to see sector 14 match the saved copy.
