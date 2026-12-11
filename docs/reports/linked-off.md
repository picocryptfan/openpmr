# linked-off report (11 Dec 2026, 13:55 UTC)

Fork `linked-off` 504ebdaa, this repository `linked-off` (code 695422a3). Radio rows: `$CLAUDE_JOB_DIR/tmp/lo-radio/{off,on,end}.json`, rx image `lo-504ebdaa-rx.elf`.

- **Default off**: store value 0 now means "never" and 1 "when linked" (`o_linked` swapped, `settings.c:10`; `ua_linked_poll` shows on 1, `uiapps.c`). The store descriptor's default stays 0. Why the swap and not default 1: the store writes every entry at each save (`ui_configuration.c:1256`), so a radio that ever saved holds 550 = 0; with the swap it reads "never". A radio whose user picked "never" (1) now gets "when linked": the one cost. On the test radio 550 read 0 = "never" after the install (row off), so it ends up off. Docs: `docs/settings-app.md`, `docs/screen-mockup.html`, the fork's `ui_configuration.h:664` comment. panelsim's `ui_scene` sets the view on, so its scenes stay as drawn (panelsim not run: calls).
- **Cause, static trace**: link open: `Pmr171UiApps_Poll` -> `cover()` -> `draw()` = `banded(0, 240, draw_page)`, the whole page in one pass. The turn that closes it: `Pmr171UiApps_Key` -> `home()` -> a 240x320 `UiLcdHy28_DrawFullRect` and `Pmr171UiKeys_Uncover()` (`DrawFrame`, `Refresh`, `UiDriver_FrequencyUpdateLOandDisplay`, `UiSpectrum_Init`), all inside `Pmr171UiKeys_Poll`, so the queued turn (and its KEY_DONE, which waits on `Pmr171UiKeys_Queued`) waited for them.
- **Cause, counters on the radio** (new `pmr171_linkdiag` words 26-29): the page in bands 18 ms total, the clear 36 ms total, **`Pmr171UiKeys_Uncover` 95 ms in one call** (row on). So the uncover is most of the old 129-143 ms; which of its four calls takes the 95 ms is not known.
- **Fix**: the linked view's page and its close are drawn one 40-row band a main-loop pass (`ua_stage_start`/`ua_stage_step`, `uiapps.c`; `cover_linked`, staged `home()`, the step at the top of the linked part of `Pmr171UiApps_Poll`). The turn is queued, popped and answered before any of it: KEY_DONE no longer waits. Other screens unchanged (`draw()` cancels a staged draw).
- **Not met**: "no pass over 20 ms": the uncover still runs as one 95 ms pass after the clear (`max_pass_ms` 95, row on). The fourth turn of row on answered in 27 ms, likely behind it (not measured).
- Host tests: `test_uiapps` 66893 checks 0 failed, `test_settings` 6411187 checks 0 failed, on this branch's code commit. Changed expectations: the 8 `ua_linked_poll` calls in `test_links_swr_linked` take 1 for "when linked" and 0 for "never" (the swap). New `test_linked_off`. Mutants (each run under `tools/capped.sh`): o_linked back: 1 failed; open on 0: 5; no finish reset: 1; no last-band cut: 1; no start row: 4; no `clear` set: the build fails (-Werror unused parameter), not a test.
- Builds on 504ebdaa: `firmware-pmr171` rc 0, 36 warnings, guards ok but layout: bank 1 65 048 B free, **488 B under the 64 KB floor** (648 B more than merge 26's 160 B over). `firmware-pmr171-rx` rc 0, 36 warnings, bank 1 139 752 B free, guards ok.

## Radio, receive only (13:52-13:54 UTC)
1. `flash-boot-test --write` of the rx image: written and verified, reset and running. `diag` problems none; `store-check` valid (layout 3).
2. Row off (550 read 0 "never"): link open, 0.3 s, turns 4 4 1 1: moved 4 4 1 1 (STATE = `df.tune_new` each), KEY_DONE 11, 8, 9, 14 ms. `max_uikeys_ms` 0 before, 6 after; staged counters 0.
3. Row on (550 set 1 "when linked" over the link): moved 4 4 1 1 (STATE = `df.tune_new`), KEY_DONE **6**, 14, 17, 27 ms. `max_uikeys_ms` 12 before (the page's longest band), 95 after (the uncover).
4. End: 550 set back to 0 "never"; 3.503 MHz LSB; panel 0; VFO mode (`cui` 0); `store-check` valid (layout 3); `diag` problems none; speaker volume byte at `ts`+8 read 0 (word 0x1E00). Hop and "USB control" were not read. No key-up, no SWD write but the install and reads. The rx image 504ebdaa is left on the radio.

Pass: the first turn's KEY_DONE under 30 ms in both (11 and 6 ms).

Next: split `Pmr171UiKeys_Uncover` across passes (frame, refresh, frequency, spectrum each a pass), with a counter for each, so no pass tops 20 ms; and find 488 B in bank 1 (or rely on `bank1-room`).
