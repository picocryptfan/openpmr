# set-fix report

Brief `docs/briefs/set-fix.md`. Branch `set-fix` in both repositories. Fork: e5eb127d, 7e4bc77f, 55d0f3ec, plus a7f322e8 (merge of fork freedv-screen 2eebf303, the FreeDV block fix, as the coordinator asked: 1 file, no conflicts). Main: 3e71124, 09206c4.

## Items

1. Covered-text check (fork e5eb127d, main 3e71124): under `-DPMR171_PANELSIM` (panelsim's main build only) `Pmr171Font_Print` records its box, background and text in the recording (tags 0x60, 0x61). `check.py` keeps which print owns each pixel; a later draw that changes an inked pixel of a print, through a window not covering that print's whole box, fails the scene with "text 'X' at x,y (wxh) covered in part at px,py by" the covering text or the draw's window and colour. A print over a whole earlier box, or a fill over it, is a redraw. Not covered: `Pmr171Font_PrintOver` (draws over what is there, no box recorded).
2. SET page (fork 7e4bc77f): rows 16 px (the 14 px font's 16 rows, baseline at row top + 13), 9 shown from y 16 to 160, scrolled to keep the selected row in view (as before); help panel y 160 to 228, 4 lines 16 px apart, wrapped at a space to fit 308 px (was 46 characters, 12 px apart, so the lines cut each other's descenders). Mockup (main 09206c4): `vSet` 16 px rows, 9 shown, help from y 160 in 16 px lines. Region and Clock were already in the mockup's SET list.
3. Popups (fork 55d0f3ec): `pop_frame()` calls the new `Pmr171MainView_Popup(true)`: every main-view part stops drawing (as `Hide`, which the channel list already uses) except the key bar, which the popup needs; `uncover()` calls `Popup(false)` first, then redraws the frame, meter scale, parts, frequency and spectrum. Covers the Modes and Band lists and every panel. While a popup is up the S meter and clock no longer update (they did, over the popup).
4. Other scenes item 1 flags: see Checks.
5. JS8 scene with the selection on a clipped row: not done (budget), in Next.

## Checks

Run detached as one script, pid in Next; logs in the job folder `sf-logs/`: panelsim before the fixes (fork files at a7f322e8), panelsim after, `node tools/mockup-shot.js`, ARM build, layout, `make -s -C firmware check test`. Results: pending at the time of writing.

## Next

1. Read the run's logs (`ps-pre.log`, `ps-post.log`, `ms.log`, `arm.log`, `lay.log`, `mk.log`) and write the checks lines and what item 1 caught here.
2. Item 5: a `js8sel` scene in `sim_main.c` and `check.py`'s list, the knob turned onto a decode row ending in "…".
3. Any scene still failing in `ps-post.log`: fix, or list here.
