# covers-4 report

Branch covers-4 (main and fork). Call budget ran out: items 2 (fix, if needed) and 3 and the ARM build and mockup render are not done.

## Items
1. Links strip second line: "One tunes at a time; radio keys work." in the fork (pmr171_uiapps_glue.c) and the mockup vLinks. Not checked by eye (no PNG read).
2. vswr on 2 m: panelsim scene vswr2m added (144.2 MHz, sim_main.c, check.py SCENES). Panelsim passes 30/30 scenes, 0 new fork warnings; lines mentioning "covered" in the log: 0. The mockup has no 2 m band (BANDS ends at 6m), so it has no 2 m vswr scene. The picture build/panelsim/vswr2m.png was not looked at.
3. Pictures main/linked/FT8 vs mockup: not compared (no mockup-shot run, no PNG reads).

## Checks
panelsim check.py (venv python) on the commit below: 30/30 scenes. Mockup render, ARM build, check-pmr171-layout.sh: not run.

## Next
1. Read build/panelsim/vswr2m.png: does "marker 144.xxx.xxx" run into "no sweep run" (ends x 172)? The code already clamps the clear box at x 173.
2. Run node tools/mockup-shot.js and compare main, linked, ft8 by eye; add a 2m band to the mockup's BANDS if a mockup 2 m scene is wanted.
3. ARM build firmware-pmr171-rx and check-pmr171-layout.sh.
