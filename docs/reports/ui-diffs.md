# ui-diffs report

Branch `ui-diffs` in both repositories. Fork 137a0f6c, main 5226535 (panelsim), 3c62523 (mockup).

## Fixed
- JS8 key bar: `{"MENU", "hold: apps"}` as the main bar (was "MENU hold" / "apps"). Fork 137a0f6c, `pmr171_js8_ui.c` 28.
- JS8 strip: "TX", "n/m" and the seconds now stop short of the clock (each clipped at `end`, as the message already was). Radio 137a0f6c; mockup `strip()` clips its parts to before the clock, 3c62523.
- TX mark: both parts were already one colour (red keyed, amber waiting); the brighter look was the bold font. "TX" now regular with a 7 px gap, as the mockup's. 137a0f6c.
- Mockup: AUTO mark on the sending view's line for an automatic reply, a "JS8 auto reply" view button (3c62523); panelsim and mockup-shot scene `js8auto` (5226535).
- `docs/screen-plan.md` §3a, the Modes list as built.

## Next
- Check run, mockup-shot and compare running (pid 3885599); then the per-picture list below.
