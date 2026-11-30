# ft8-fixes: no decode work during TX, the candidate search in slices, a clean fork build, the Python codec

Brief `docs/briefs/ft8-fixes.md`. Running record; updated with each commit.

## Items
1. TX: engine `fx_cut` (test `test_ft8` `test_cut`); fork glue: no feed, no slice while TX or a key-up is pending, the slot dropped.
2. Search split: `firmware/ft8/fx_search.h`, `fx_search_step` in `fx_engine.c`, `FX_SEARCH_ROWS` 4 (30 slices of 120 rows). Test `test_search`.
3-4. Fork Makefile: ft8_lib in `build-ftl/`, `-w`. Builds pending.
5. Python codec and vectors: done (1d18f9e).

## Next
Check the runner's log (`run.sh` in the job's log folder): host checks and the three fork builds; then finish this report.
