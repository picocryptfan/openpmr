# covers report

Brief `docs/briefs/covers.md`. Branch `covers` in both repositories.

## Items

1. Start-up rows (fork 7a2a2af0): row clears 16 px (were 12); extra lines need 16 px above `SU_END` (224), so "firmware changed" no longer lands at y 212 over the GPLv3 line at 226.
2. Step text (fork 7a2a2af0): "STEP …" printed unpadded at 148; a longer old step cleared from its end, never past the S label's first x. The S label printed unpadded, right at the VFO line's edge; a longer old value cleared from its old start, never over the step. No position changes.

## Covers

Pre run: not made; the merge-check lock was held past 590 s. Before: set-fix's list (43 distinct).

## Next

Panelsim after items 1-2, then item 3 (apps tile, key bar, vswr, linked), item 4 (js8sel), item 5.
