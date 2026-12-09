# about-scroll: ABOUT's long lines scroll when picked

Written 9 Dec 2026 from `date -u` at the end. Main branch about-scroll, fork branch about-scroll.

- Pick: the knob (and UK_UD) moves a highlight (amber-dark fill) row to row, no wrap; the list scrolls so it is shown (ua_state_t.about_sel; about_key in firmware/uiapps/uiapps.c).
- Pace: a picked value too long for its place scrolls left, 1 character each 300 ms (3.3 a second), 1500 ms pause at the start and at the end, then again from the start (ua_about_offset, UA_ABOUT_STEP_MS, UA_ABOUT_PAUSE_MS). Unpicked values stay cut off, right-aligned, as before.
- Only the picked row redraws while it scrolls (glue about_poll: banded() of that row alone, on the loop's clock, not the 250 ms links gate). A key starts the scroll from the beginning again. The rows now end at y 216 (row height 21, was 22): nothing under the key line.
- Fork: drivers/pmr171/pmr171_uiapps_glue.c (ab_fill, ab_paint, about_poll), pmr171_uiapps_glue.h (two sim-only readers).
- Tests: test_uiapps (pick, follow, no wrap, pace) in firmware/test/test_uiapps.c; panelsim scenes aboutpick and aboutscroll (Source code picked, at start and three characters on), check_about_scroll in tools/panelsim/check.py (only the picked row's value differs between them), aboutend now picks the last row.
