# rx-spectrum: the rest of rx-sound, the spectrum, waterfall and screen faults

Agent: pmr171-dev, Opus high (code that runs on the radio). Call budget 55, hard (room for the checks run): about 6 for reading, 35 for code, tests and pictures, 6 for the checks, the last 8 for the plan and the report. Items are in priority order: if calls run short, the last ones go undone. Written 1 Dec 2026 15:27 UTC by the coordinator. Building lane, both repositories. Worktrees and base commits in the start message: `master` and fork `pmr171` with `rx-sound` (items 1, 2 and 6) and `ui-panels` merged.

## Why

`rx-sound` ran out of calls after its items 1, 2 and 6 (`docs/reports/rx-sound.md`). Its items 3, 4, 5 and 5a are this job, as `docs/briefs/rx-sound.md` words them, with the owner's words there. Read that brief's items 3, 4, 5 and 5a, not the rest.

## Read only

`docs/briefs/rx-sound.md` items 3 to 5a; `docs/reports/rx-sound.md`, `docs/reports/ui-panels.md`, `docs/reports/main-view.md`, `docs/reports/fonts.md`; the mockup's `vMain`, `drawSpec`, `drawWf`, `PAL` and `wfShift` (`docs/screen-mockup.html`); in the fork `pmr171_mainview_glue.c`, UHSDR's `ui_spectrum.c` and the PMR-171 layout. The owner's photo, local only (look, never commit): `/home/user/.claude/uploads/8d7d82b5-9f75-4cd0-9e47-6a4934651816/c308bdbe-image.jpg`.

## What to do

1. **Layout and spectrum** (`rx-sound` item 3): top rows 0-59, the spectrum rows 60-119, the waterfall rows 120-239 with the key line over its last 12 rows while shown; the frequency's baseline at 41, the meter at y 22, the VFO line's baseline at 56 (the mockup at b847bb2). The spectrum as `drawSpec`. Where `ui-panels` already drew the TX triangle or the background, keep its work.
2. **The photo's faults** (`rx-sound` item 4), each found in a panelsim scene first.
3. **Mode by band** (`rx-sound` item 5).
4. **The waterfall's resolution and scrolling** (`rx-sound` item 5a): the measurements first, then the cheap fixes; what isn't cheap goes in Next with its cost. Then bind the Spectrum panel (BW held): `ui-panels` left its rows stored only and marked ` *` (`docs/reports/ui-panels.md`); each row drives the setting it names, and loses its mark.
5. **Plan**: add to `rx-sound`'s plan in `docs/device-runs.md` what the owner looks at for items 1 to 4.
6. **Report** `docs/reports/rx-spectrum.md`, at most 40 lines: each item with its commits and tests, the pictures, the measurements, the warnings, Next.

## Leave alone

No device calls. No TX path, `firmware/txpolicy/`, `firmware/expander/`, the band path's tables, the settings loader `rx-sound` fixed. Never write the serial EEPROM or flash sectors 0, 14 or 15. Commit nothing from `vendor/` or `swd/`. `firmware/mainview/mainview.h` stays free of `<stdbool.h>`: UHSDR's `bool` is its own int typedef, and a header both sides include must not redefine it (the panelsim build broke on this in `rx-sound`).

## Checks

On the final commits, one run: `setsid nohup tools/job-checks.sh . >/dev/null 2>&1 &`, then find its pid with `pgrep -n -f 'job-checks.sh \.'` (not `$!`, which is setsid's) and wait on it in one call (`timeout 590 tail --pid=<pid> -f /dev/null; cat build/job-checks.txt`, again if it is still running). If its builds are still queued after two waits, hand back with the pid and `build/job-checks.txt`; the coordinator finishes them. Panelsim 9/9 scenes or more; warnings within `tools/warnings-baseline`, or the report names each new one; the layout, EEPROM, pin and bool-order checks pass.

## Done when

Branch `rx-spectrum` is pushed in both repositories with the checks passing. Hand back at most 8 lines.
