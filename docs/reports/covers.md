# covers report

Brief `docs/briefs/covers.md`. Branch `covers` in both repositories.

## Items

1. Start-up rows (fork 7a2a2af0): row clears 16 px (were 12); extra lines need 16 px above `SU_END` (224), so "firmware changed" no longer lands at y 212 over the GPLv3 line at 226.
2. Step text (fork 7a2a2af0): "STEP …" printed unpadded at 148; a longer old step cleared from its end, never past the S label's first x. The S label printed unpadded, right at the VFO line's edge; a longer old value cleared from its old start, never over the step. No position changes.

## Covers

Pre run: not made; the merge-check lock was held past 590 s. Before: set-fix's list (43 distinct).

## Checks

None finished. Panelsim (pid 411114, waiting on the merge-check lock from 10:56 UTC, merge check 8 done 11:09) was still running at 11:14 UTC with the call budget spent; stopped by its group, confirmed gone. No ARM build, mockup render or host suite run on fork 7a2a2af0. Items 1-2 are unverified.

## Next

1. Panelsim on fork 7a2a2af0: `check.py` all scenes, 0 new fork warnings; the step/S-label and start-up covers gone from the list; read main.png and startfail.png against the mockup (S label and step in place, "firmware changed" absent or above 224).
2. Item 3: vswr (strip text under "best SWR", "3" under the warning line, "no sweep run" under the head fill x 160-319 y 17-50, "1 empty" under "marker"), apps grid tile and key bar fills, linked "AF": each at its draw in `pmr171_uiapps_glue.c`.
3. Item 4: read js8sel.png. Item 5: `COVERED_FAILS = True`. Then the ARM build, layout free bytes, `make -s -C firmware check test`.
