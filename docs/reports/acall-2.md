# acall-2: A-CALL finished (report, running record)

Brief `docs/briefs/acall-2.md`. Base main 0fa587c6, fork eea147a2. Branch `acall-2` in both.

## Done
- panelsim links A-CALL: `tools/panelsim/mainbuild.py` builds `pmr171_acall_glue.c`, `acall/acall.c` and `cwtext/cwtext.c` (the real `cwt_expand`); stubs (`tools/panelsim/main/stubs.c`, end): the TEXT sender (takes every text, never busy), `Pmr171Gps_Grid`/`_UtcMs` (none), `pmr171_txr_count`/`_last`. New scenes: `acall`, `acallrun`, `radiopre`.

## Next
- Run panelsim on the item 1 commit; then t9 entry (item 2), web presets (item 3), the checks.
