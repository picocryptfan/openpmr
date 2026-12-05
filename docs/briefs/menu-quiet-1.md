# menu-quiet-1: reading a menu row must change nothing (the scope flashes while the app is connected)

Agent: pmr171-dev, Opus high (code in the image that goes to testers). Call budget 30, hard: 4 for reading, 14 for the fixes and the audit, 4 for the test, 8 for the checks and the report. Run times: each build 3-6 min (builds queue on a lock; a merge check may be building when you start), panelsim about 5 min, `make check test` 5-15 min. Run each long one detached and wait in calls of at most 280 s; the waits count in the budget. Written 5 Dec 2026 04:10 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

The owner (5 Dec 2026), with the app connected over USB-C: "the spectrum and waterfall screen on the PMR flashes top down very quickly every second."

## What the coordinator found (SWD breakpoint, build usb-storm-2)

`UiSpectrum_Init` is hit again and again, called from `UiMenu_UpdateItem` at `drivers/ui/menu/ui_menu.c:2319`. The caller is `Pmr171Menu_PushPoll` (`drivers/pmr171/pmr171_menu_glue.c` about line 369). While a session is open, it walks every menu row with `look_at(..., MENU_RENDER_ONLY, 0, ...)` to push changed settings. `MENU_SPECTRUM_MAGNIFY` calls `UiDriver_SpectrumChangeLayoutParameters()` whether or not the value changed, so each pass clears and redraws the scope. The same pattern is in the spectrum mode row (about line 2409: `UiDriver_SetSpectrumMode` and `UiSpectrum_ResetSpectrum`), FM tone burst (about 1020-1029: `tone_burst_active = 0`, `AudioManagement_LoadToneBurstMode`) and the FM sub-audible decode tone (about 999).

## Start

Worktree `/home/user/Work/pmr171-wt/menu-quiet`, branch `menu-quiet` in both repositories (main 5c5bea2a, fork e013b29d). Read only the ranges above and what they lead to.

## What to do

1. **Fix the rows above** so a `MENU_RENDER_ONLY` read has no side effect: run each action only when the value changed (`var_change`) or the mode is not render-only, and keep what UHSDR's own menu does on a real change or a set-to-default.
2. **Audit `ui_menu.c`** and the other handlers `look_at` can reach (the config menu, `UiMenu_GetSystemInfo`) for any other row whose render-only read writes state, calls the codec, audio or spectrum code, beeps or draws outside the row. Fix each one and list it in the report with its line.
3. **A check that fails before the fix**: a host test or a panelsim scene that renders every menu row render-only, the way `Pmr171Menu_PushPoll` does, and finds no call to `UiSpectrum_Init` or `UiSpectrum_ResetSpectrum` and no change to the state it can see. Say whether it failed before the fix.

Don't change the release name, TX Lock's default, the TX range's default or how often the push poll runs.

## Leave alone

`web/`, the store's format, `tools/swd/`, the expander's band select and the clocks. Sectors 0, 14 and 15 and the serial EEPROM: never erased or written, and the flash guard's checks must still pass. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md`, `docs/status-archive.md` or `docs/tester-guide.md`. Scratch goes under `$CLAUDE_JOB_DIR/tmp/mq-*`, never `/tmp`. Every test, simulator and runner goes through `tools/capped.sh`. Stop every run you start; never hand back with one going.

## Checks

- `tools/build-uhsdr.sh firmware-pmr171`, then `firmware-pmr171-rx`, then `both`, once each and never two at a time: warnings 37, 37 and 38, no bool order FAIL; `tools/check-pmr171-layout.sh` on each pmr171 ELF, with bank 1 free;
- `~/Work/.venv/bin/python -I tools/panelsim/check.py` through `tools/capped.sh`: rc 0, every scene passing, with the count;
- `make -s -C firmware check test` through `tools/capped.sh`, only if a file it compiles changed: rc 0, with the names of any failing.

Commit and push after each step, in both repositories where both change.

## Report

`docs/reports/menu-quiet.md`, at most 20 lines: the rows fixed (with lines), the audit's other finds, the new check and whether it failed before, the checks with their results, Next. Commit it alone. Push the branch in both repositories. Hand back at most 4 lines.
