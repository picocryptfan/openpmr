# settings-move-2-review

Reviewed main `acc6f842..9cce7109`, fork `28a54112..3689e039` (diffs only, no build, no device). Verdict at the end.

## Findings

1. `web/olivia.js:60,73`: `findTot` matches the label "TOT-TIMER", and that menu item is gone; the table row is "TX timer" (437). From this merge on, the web app's Olivia warning that the TX timer ends a send early never shows. `web/test/olivia.test.js:67` feeds its own "TOT-TIMER" item, so node still passes. Blocks the merge (a one-line fix): match key 437, or the V1 alias.
2. `firmware/settings/settings.c:96` (VOX, `ST_F_TX`) with `pmr171_uiapps_glue.c:295,421`: turning VOX off is refused while transmitting, and refused over the link (7), when VOX itself keyed TX. Before this branch the link could turn it off (VOX_EN was not in `tx_ids`). Turning VOX level to 0 still stops it, and so does the TX timer when it's on. Fix soon: refuse only arming in TX (VOX 0 to 1, VOX level 0 to more), never off.
3. `settings.c:98`: VOX level has no TX flag, but with VOX on, 0 to more arms VOX the way VOX on does. Minor; fold into 2.
4. `pmr171_uiapps_glue.c:365` (line in gain): UHSDR's case set `ts.tx_gain[ts.tx_audio_source]` for every non-mic source, USB audio and USB I/Q included. The row sets only line left (and right). With USB audio picked, neither the radio nor the link can set the USB TX gain now; only the host's USB volume can (`usbd_audio_if.c:463`). The report doesn't say so. Minor: say it in the help, or give USB gain its own row in a later group.
5. `tools/panelsim/main/stubs.c:76-79`, `sim_main.c` `set_write_check`: item 1's claim holds for rows 13, 14, 16 and 17, and the TX EQ and compressor rows count both calls exactly. But Mic gain's `Codec_SwitchMicTxRxMode`, the `UiDriver_RefreshEncoderDisplay` of TX audio, mic and line, and the line gain's copy to right are not counted, and line gain reads back left only, so dropping any of these passes. Fix soon: count those two stubs, and add a check with line in right picked.
6. Fork state: `origin/pmr171` (c196fdae) doesn't contain settings-move's fork commit 28a54112, though master merged settings-move. Master built against `pmr171` today lacks the Display and Sound setters. For the coordinator: merge settings-move's fork branch (or this one, which holds it) into `pmr171` along with master.
7. `pmr171_menu_glue.c:135`: the mode panel (Mic gain via the kept case, the compressor) refuses only in TX, not with a PTT asked for; the TX rows got that in 550d0422. This predates the branch. Minor: add `|| ts.ptt_req`.
8. `pmr171_cat_glue.c:475`: CAT mic gain takes 0-99 (below MIC_GAIN_MIN 2) with no TX check; it is applied at the next TX switch. This predates the branch. Minor: clamp to 2.
9. `docs/settings-app.md:28-34` is out of date: TX flags are now on tune power, mic and line, and VOX; TX bass and treble go -20 to 5, not 6. Minor, docs.
10. Cosmetic: an empty `#ifdef PMR171_BOARD`/`#endif` is left in `ui_menu_structure.c` (about line 109). `tx_ids` (`pmr171_menu_glue.c:31-32,45`) still lists five removed items. Minor.

## The brief's questions

- TX rows: the 10 TX rows carry the flag, and `test_settings` pins the exact set. They are refused on the page and over the link, through `tx_busy` and through `RowSetLink`. The kept Mic gain case is reached only from the mode panel, in RX (see 7). TX lock, TX range and the SWR trip are untouched: `ui_configuration.c` is not in the diff. A tune-power write during an SWR sweep is caught by `power_is_lowest` (`pmr171_swrsweep_glue.c:79`).
- Setters against UHSDR: ranges match, and so do the store variables, so the store ids are unchanged; defaults stay in the store descriptors. Side effects are kept, except item 4 and the in-TX codec call, which can't be reached. The TOT's 61 shows "off" on the page and on the link (both use `st_text`). The VOX lock still clears on off (`vox.c:81`).
- Choices: VOX's TX flag is right for arming and wrong for off (2). Keeping Mic gain's case is right: `UK_MENU_MIC` maps to `MENU_MIC_GAIN` (`pmr171_menu_glue.c:82`), with the same range and codec call. TX bass and treble at -20 to 5 is right: that's UHSDR's menu and encoder (`MAX_TX_BASS`, `ui_driver.c:4037`); the store's 6 is only a load bound.
- Removed items: no CAT, oproto, CLI (`pmr171/`), panelsim or V1-map use is left, apart from 1 and 10.
- Bank 1: merging adds 0 B. The fork's extra commit is the release name at the same length; master's extras are docs only. 67,644 B free is 2,108 B above 64 KB.
- Last job's checks (run 772641, `checks.sh`, pids 772641 and 772643, 27 min in): panelsim rc 0, node rc 0, make rc 0 so far. The rx build, both builds and the layout check had not reported at review end. Left running, as the brief says.

Verdict: merge after fixes. Fix 1 before the merge. 2, 4 and 5 soon after. 6 is a merge step for the coordinator.
