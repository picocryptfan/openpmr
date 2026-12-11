# linked-off report (11 Dec 2026)

Fork `linked-off`, this repository `linked-off`. Running record; final text replaces this.

- Default off: store value 0 now means "never" (o_linked swapped, `ua_linked_poll` shows on 1). Done, not yet on the radio.
- Long pass, static trace: link open: `Pmr171UiApps_Poll` -> `cover()` -> `draw()` = `banded(0, 240, draw_page)`, the whole page in one pass. Turn closing it: `Pmr171UiApps_Key` -> `home()` -> full-screen clear (`UiLcdHy28_DrawFullRect` 240x320) and `Pmr171UiKeys_Uncover()` (frame, refresh, frequency, `UiSpectrum_Init`), all inside `Pmr171UiKeys_Poll`. Times per section: counters added, not yet read.
- Fix: both drawn one 40-row band a main-loop pass (`ua_stage_*`), the turn's KEY_DONE no longer waits on them. Not yet built.

Next: commit, mutants, both builds, radio rows.
