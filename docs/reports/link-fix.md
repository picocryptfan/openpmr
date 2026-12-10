# link-fix report

Brief: `docs/briefs/link-fix.md`. Branch `link-fix` in both repositories. Running record; final form at the end.

## 1. CAT 0x42
- Cause: the glue sent BAND held (fork `pmr171_chanui_glue.c`, old :392-:396), which opens the list from VFO mode; 0 acted only in channel mode.
- Change: `chanui_cat_mode` (`firmware/chanui/chanui.c`): 1 enters channel mode on the channel in use (VFO: the last one or the next in use; list: the one in use when it opened) or recalls it in channel mode; 0 leaves channel mode or the list for VFO. Refused in a scan, the channel menu, pick, name entry, confirm; 2+ ignored. Glue: refused in TX and with UHSDR's menu up; saves the VFO before ENTER.
- Tests: `test_chanui` t_cat; 18 mutants (each line of `chanui_cat_mode` taken out), all killed (13 by the test, 5 by the build).

## Next
Item 2 (CHAN_READ paging), item 3 (Import from a client), builds, checks.
