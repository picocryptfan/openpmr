# ui-fix: one job per key press, and no flashing redraws

Agent: pmr171-dev, Opus high (code that runs on the radio). Call budget 45, hard (room for the checks run): about 6 for reading, 25 for code and tests, 6 for the checks, the last 8 for the report. Items are in priority order. Written 1 Dec 2026 13:55 UTC by the coordinator. Worktrees `~/Work/pmr171-wt/ui-fix` and its `uhsdr/`, branch `ui-fix` in both, from branch `key-codes` (main `ae96a97`, fork `6e570c82`: image G plus the key log, so the next image names the six unknown keys).

## Why

The owner on image G, 1 Dec 2026 13:50 UTC: "Quick press menu changes step and also opens menu. I am in band and the reflashing of the screen to write the change is annoying. Stock didn't do that. Same for the waterfall. Short press on the encoder also still opens the old uhsdr settings page."

## Read only

`docs/reports/ui-keys.md`, `docs/reports/main-view.md` (Differences left), `docs/stock-firmware.md` § 1 (the keys), the fork's key glue (`Pmr171UiKeys_*`), `pmr171_mainview_glue.c`, and in UHSDR, by function, where a button or encoder press still reaches UHSDR's own handlers (`UiDriver_*Button*`, the menu open), and `ui_spectrum.c`'s waterfall draw.

## What to do

1. **One job per press:** code 10 (MENU and the knob press): short is the step only; long opens UHSDR's menu until `ui-apps` brings ours. A key our map handles never also reaches UHSDR's own handling: find where it still does and stop it, for every key, not just code 10. Host test: each key, short and long, reaches exactly one handler.
2. **No flashing:** the band list, the step underline, the typed frequency and each value change redraw only the cells that changed, drawn over in place, never cleared to black first. The waterfall scrolls with no visible clear. Panelsim can't show flicker: add a count of large fills per change to the sim and check it stays at the changed cells.
3. **If calls remain:** `main-view-4`'s leftovers: the waterfall's centre line colour, the blue box in the spectrum, the red TX triangle, the `#0a0a09` background.
4. **Report** `docs/reports/ui-fix.md`, at most 30 lines: each item with commits and tests, what's left, Next.

## Leave alone

No device calls. No TX path, `firmware/txpolicy/`, `firmware/expander/`, the band path and `pmr171_rfpath_glue.c` (`rx-fix` is changing them). Never write the serial EEPROM or flash sectors 0, 14 or 15. Commit nothing from `vendor/` or `swd/`.

## Checks

On the final commits, one run: `setsid nohup tools/job-checks.sh . >/dev/null 2>&1 &`, then `p=$(pgrep -n -f 'job-checks.sh \.')` and wait on it in one call (`timeout 590 tail --pid=$p -f /dev/null; cat build/job-checks.txt`, again if it is still running). If its builds are still queued after two waits, hand back with the pid. Warnings within `tools/warnings-baseline`, or the report names each new one; the layout, EEPROM, pin and bool-order checks pass.

## Done when

Branch `ui-fix` pushed in both repositories with the checks passing. Hand back at most 8 lines.
