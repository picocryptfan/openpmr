# ui-panels: the mockup's quick panels on the radio, and the main screen's last differences

Agent: pmr171-dev, Opus high (code that runs on the radio). Call budget 55, hard (room for the checks run): about 8 for reading, 30 for code, tests and pictures, 6 for the checks, the last 6 for the plan and the report. Items are in priority order: if calls run short, the last ones go undone. Written 1 Dec 2026 14:38 UTC by the coordinator. Building lane, both repositories. Worktrees and base commits in the start message: `master` and fork `pmr171` with `fonts`, `rx-fix` and `ui-fix` merged.

## Why

The owner, 1 Dec 2026, on image F: "You can't key frequencies or change the scroll speed or navigate menus", and on the mockup: "I want it exactly as you showed me in the artifact. We will test from there". `ui-keys` put the key map, band list, typed frequency and step on the radio and left the panels (`docs/briefs/ui-keys.md` item 2). Without them AF, RF, BW and DSP open nothing, and the owner can't set the volume or gain while testing receive.

## Read only

- `docs/briefs/ui-keys.md` item 2 (how a panel behaves), `docs/reports/ui-keys.md`, `docs/reports/ui-fix.md`, `docs/reports/fonts.md`, `docs/reports/main-view.md`.
- The mockup (`docs/screen-mockup.html`), its script by name: `POP` (each panel's rows, ranges, values), `drawPop`, `popKey`, `span`, `scale`, `K`, `MAIN`, `C`, `PAL`, `drawSpec`.
- `firmware/rxpanel/`, `firmware/uikeys/`; in the fork, `pmr171_mainview_glue.c` and where `uk_route` hands key events to their handler.
- `docs/stock-firmware.md` § 1 for what each key's panel holds in the stock.

## What to do

1. **Panels:** AF, RF, BW (the span panel), DSP first, then PA, CW, CTCSS, USB audio, offset, each drawn as `drawPop` with the `fonts` job's text, on the values `firmware/rxpanel` and UHSDR already hold. The knob and ◀ ▶ change a value, ▲ ▼ pick a row, MENU or the knob press closes, the panel's own key closes, any other key closes it and does its own job. A value change draws over in place, no clear first (`ui-fix` item 2). A value with nothing behind it yet is drawn and marked, not faked. PA's power is stored only: no TX call is reached. Host test: each panel's rows and ranges, and the closing rules.
1a. **UHSDR's menu, until `ui-apps` replaces it:** the owner, about 15:07 UTC, with MENU held on image H: "That menu is still there and can't be navigated". Since `ui-fix` no raw code reaches UHSDR's buttons, so its menu gets no input. While it is open, `uk_route` gives it our keys as UHSDR's menu expects them: ▲ ▼ and the knob move between rows, ◀ ▶ change the value (or the knob, as UHSDR does), the knob press or ◀ ▶ opens a submenu, MENU closes it and the main screen's map returns. Host test of the routing; say in the report what UHSDR's buttons each key reaches.
2. **The red TX triangle and the background** (`docs/reports/ui-fix.md` § 3), as the mockup's `C` and `drawSpec`; `rx-sound` does the blue box, the centre line and the waterfall in parallel, so leave those.
3. **Fill count:** a panelsim scene that opens the band list, moves a row, types a frequency and opens AF and changes it, counting the fills over 500 px per change; none expected after the first draw (`docs/reports/ui-fix.md` Next 2).
4. **Pictures:** each panel done, the mockup's and ours side by side with `tools/panelsim/compare.py`, every difference listed.
5. **Plan** in `docs/device-runs.md`: the owner opens each panel and changes each value on the radio; the coordinator builds the image from the merge.
6. **Report** `docs/reports/ui-panels.md`, at most 40 lines: each item with its commits and tests, the picture paths and differences, the warnings, Next.

## Leave alone

No device calls. No TX path, `firmware/txpolicy/`, `firmware/expander/`, the band path, other config ids. Never write the serial EEPROM or flash sectors 0, 14 or 15. Commit nothing from `vendor/` or `swd/`.

## Checks

On the final commits, one run: `setsid nohup tools/job-checks.sh . >/dev/null 2>&1 &`, then find its pid with `pgrep -n -f 'job-checks.sh \.'` (not `$!`, which is setsid's) and wait on it in one call (`timeout 590 tail --pid=<pid> -f /dev/null; cat build/job-checks.txt`, again if it is still running). If its builds are still queued after two waits, hand back with the pid and `build/job-checks.txt`; the coordinator finishes them. Warnings within `tools/warnings-baseline`, or the report names each new one; the layout, EEPROM, pin and bool-order checks pass.

## Done when

Branch `ui-panels` is pushed in both repositories with the checks passing. Hand back at most 8 lines.
