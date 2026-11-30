# ft8-fixes: no decode work during TX, the candidate search in slices, a clean fork build, the Python codec

Brief `docs/briefs/ft8-fixes.md`. Running record; updated with each commit.

## Items
1. TX: engine part done (`fx_cut`, test `test_ft8` `test_cut`); glue pending.
2. Search split: `firmware/ft8/fx_search.h`, `fx_search_step` in `fx_engine.c` (ft8_lib's search, same sync scores, heap and order, `cfg.search_rows` rows a slice, `FX_SEARCH_ROWS` 4: 30 slices of 120 rows). Test `test_ft8` `test_search`: the sliced search equals `ftx_find_candidates` exactly (FT8 and FT4, min score 0 and 10, rows 1, 7, 4, 1000).

## Next
Glue (fork): no slice or feed while TX or a key-up is pending, `fx_cut`, DWT count of the longest slice; FT8_STATE trailing u32; Makefile items 3 and 4; Python codec.
