# settings-move-5

Floors (merge of flash-room-2, 0 conflicts, build at 23352a6c / fork 4e68929e): bank 1 69,524 B free, sectors 8-9 45,911 B free (216,233 B used).

- Item 1 (main 4e76b125, fork 87399f31): model names via `st_model_name` (weak NULL default in settings.c, the glue's from `Pmr171_ModelName`); `test_model_name` failed (4) with "6: PMR-171" put back. `tx_ids` and its pin drop the model id; menuwalk's `item[]` loop skips the sentinel (failed 3 with an item after it); `pmr171_edge_min`/`_def` gone; panelsim checks SetEdges' CW argument in USB and CW and `pmr171_band_pull` directly. Also: `st_desc` returns empty for a row past the table (GCC's overread check needed it).

Next: build and layout check of item 1, panelsim throwaway run, then group 5 Modes.
