# main-view-2: finish the main screen to the mockup, with the pictures side by side

Agent: pmr171-dev, Opus high (code that runs on the radio). Call budget 60, hard (room for the checks run): about 6 for reading, 36 for code and pictures, 6 for the checks, the last 8 for the report. Items are in priority order: if calls run short, the last ones go undone. Written 1 Dec 2026 03:15 UTC by the coordinator. Building lane, both repositories. Carries on `main-view` in its worktrees and branches.

## Why

The owner, 1 Dec 2026: "I want it exactly as you showed me in the artifact. We will test from there". `main-view` (report `docs/reports/main-view.md` in the worktree, § Known differences and Next) laid out the main screen and stopped at its budget: panelsim builds only two of nine scenes, the checks are unconfirmed, and the colours, strip, VFO line and text sizes still differ from the mockup.

## Read only

- `docs/reports/main-view.md` in the worktree, whole (it is short).
- `docs/screen-mockup.html`, by name: `C`, `PAL`, `strip`, `mainSegs`, `bigFreq`, `sMeter`, `vfoLine`, `drawSpec`, `drawWf`, `drawBar`.
- `tools/mockup-shot.js`, `tools/panelsim/README.md`, the fork's `drivers/pmr171/pmr171_mainview_glue.c` and `firmware/mainview/`.

## What to do

1. **panelsim:** add `#include <stdlib.h>` to `tools/panelsim/main/sim_main.c`; `~/Work/.venv/bin/python -I tools/panelsim/check.py` passes all its scenes, and the five main-view scenes render.
2. **Colours and marks:** the mockup's colours from `C` (the background, strip, panel and amber accent), the spectrum's filled trace, grid, passband and TX marks as `drawSpec`, and the waterfall palette `PAL`. In the layout table, keyed as the rest.
3. **Strip and VFO line:** the strip's items as `mainSegs` (the clock from the RTC if one runs, else left off and listed, never a made-up time; AGC; PA power from the setting); the VFO line's right as `vfoLine` (the S-label from UHSDR's meter, not volts); the step underline under its digit as `bigFreq`; split as the mockup's split scene.
4. **Text that doesn't fit:** with UHSDR's fonts, the nearest fit for each text the mockup draws (the key line's four pairs, the S-meter labels), a smaller UHSDR font where one exists. A table in the report: each text item, the mockup's size, ours, fits or not, for a later fonts job.
5. **Pictures side by side:** a script composing each scene's mockup PNG and ours into one, `build/panelsim/cmp_<scene>.png` (main, lsb, fm, strong, split). Look at each and list every visible difference left in the report.
6. **Checks:** as below.
7. **Report:** rewrite `docs/reports/main-view.md`, at most 40 lines: what's done across both jobs with commits and tests, the text table, the differences left, the picture paths, the checks, Next.

## Leave alone

No device calls. No TX path, `firmware/txpolicy/`, `firmware/expander/`, the band path, config ids. Never write the serial EEPROM or flash sectors 0, 14 or 15. Commit nothing from `vendor/` or `swd/`.

## Checks

On the final commits, one run: `setsid nohup ~/Work/pmr171-open-source/tools/job-checks.sh . >/dev/null 2>&1 & echo $!` from the worktree (the script is on master, not yet in your branch), then wait on that pid in one call (`timeout 590 tail --pid=<pid> -f /dev/null; cat build/job-checks.txt`, again if it is still running). It runs `make -C firmware check test`, the panelsim check, the SWD tests, and `firmware-pmr171` then `firmware-pmr171-rx`, each build waiting its turn. If its builds are still queued after two waits, hand back with the pid and `build/job-checks.txt`; the coordinator finishes them. Warnings within `tools/warnings-baseline`, or the report names each new one; the layout, EEPROM, pin and bool-order checks pass.

## Done when

Branch `main-view` is pushed in both repositories with the checks passing. Hand back at most 8 lines.
