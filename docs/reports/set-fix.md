# set-fix report

Brief `docs/briefs/set-fix.md`. Branch `set-fix` in both repositories. Fork: e5eb127d, 7e4bc77f, 55d0f3ec, plus a7f322e8 (merge of fork freedv-screen 2eebf303, the FreeDV block fix, as the coordinator asked: 1 file, no conflicts). Main: 3e71124, 09206c4.

## Items

1. Covered-text check (fork e5eb127d, main 3e71124): under `-DPMR171_PANELSIM` (panelsim's main build only) `Pmr171Font_Print` records its box, background and text in the recording (tags 0x60, 0x61). `check.py` keeps which print owns each pixel; a later draw that changes an inked pixel of a print, through a window not covering that print's whole box, fails the scene with "text 'X' at x,y (wxh) covered in part at px,py by" the covering text or the draw's window and colour. A print over a whole earlier box, or a fill over it, is a redraw. Not covered: `Pmr171Font_PrintOver` (draws over what is there, no box recorded).
2. SET page (fork 7e4bc77f): rows 16 px (the 14 px font's 16 rows, baseline at row top + 13), 9 shown from y 16 to 160, scrolled to keep the selected row in view (as before); help panel y 160 to 228, 4 lines 16 px apart, wrapped at a space to fit 308 px (was 46 characters, 12 px apart, so the lines cut each other's descenders). Mockup (main 09206c4): `vSet` 16 px rows, 9 shown, help from y 160 in 16 px lines. Region and Clock were already in the mockup's SET list.
3. Popups (fork 55d0f3ec): `pop_frame()` calls the new `Pmr171MainView_Popup(true)`: every main-view part stops drawing (as `Hide`, which the channel list already uses) except the key bar, which the popup needs; `uncover()` calls `Popup(false)` first, then redraws the frame, meter scale, parts, frequency and spectrum. Covers the Modes and Band lists and every panel. While a popup is up the S meter and clock no longer update (they did, over the popup).
4. Other scenes item 1 flags: see Checks.
5. JS8 scene with the selection on a clipped row: not done (budget), in Next.

## Checks

One detached script, `run.sh` pid 334794 (session 334794), still running at hand-back after the merge-check lock held it about 25 min; logs in the job folder `tmp/sf-logs/`. Finished: panelsim before the fixes (fork glue files at a7f322e8, the check at e5eb127d/3e71124): `pre exit 1`, every scene but boot and test FAIL. Not yet finished: panelsim after (`ps-post.log`), `node tools/mockup-shot.js` (`ms.log`), ARM build (`arm.log`), layout (`lay.log`), `make -s -C firmware check test` (`mk.log`). No checks line is written from an unfinished log: none of items 2 and 3 is verified yet.

What item 1 caught (first 15 unique in `ps-pre.log`): the start-up screen's rows, redrawn with a 12 px rect (y 84-95, 100-111, 116-127) under 16 px text ("temperature sensor", "serial EEPROM", "PA bias", the "…" at 296), and "based on UHSDR, GPLv3" at y 226 covered by "firmware changed". Likely cause of every other scene failing: the start-up draws are in each scene's recording and the check does not reset at the scene's start, as `pmr171_text_lost` does (guess, not checked). Whether the set and modes scenes show their own covers (rows, S label) is not yet read.

## Next

1. When pid 334794 ends: read the logs above and write the checks lines; `git -C uhsdr status` must be clean (the script restored the glue files after the pre run).
2. Item 1: reset the check at the scene's start for scenes past start-up (a marker from `sim_main.c` where `pmr171_text_lost = 0`, clearing `owner`, `texts`, `covered`); decide whether a row redrawn by a rect shorter than the font's 16 rows counts (it leaves 4 rows uncleared: a real leftover when the new text's descenders differ); then rerun pre and post and list what each scene shows.
3. Fix the start-up rows (rect at the font's 16 rows) and whatever else the post run flags, or list it here.
4. Item 5: a `js8sel` scene in `sim_main.c` and `check.py`'s list, the knob turned onto a decode row ending in "…".
