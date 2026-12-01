# main-view-3: the main screen's last differences from the mockup

Agent: pmr171-dev, Opus high (code that runs on the radio). Call budget 50, hard (room for the checks run): about 5 for reading, 30 for code and pictures, 6 for the checks, the last 6 for the report. Items are in priority order: if calls run short, the last ones go undone. Written 1 Dec 2026 about 03:40 UTC by the coordinator. Building lane, both repositories. Carries on branch `main-view` in its worktrees; the coordinator merges all three jobs at the end.

## Why

The owner, 1 Dec 2026: "I want it exactly as you showed me in the artifact. We will test from there". `main-view-2` (report `docs/reports/main-view.md`, § differences and Next) left four differences, and put the supply volts in the strip where the mockup has them elsewhere.

## Read only

- `docs/reports/main-view.md`, whole (it is short).
- `docs/screen-mockup.html`, by name: `C`, `PAL`, `strip`, `mainSegs`, `bigFreq`, `sMeter`, `vfoLine`, `drawSpec`, `drawWf`, and the `PWR` entry in `MAIN` (the meter choice).
- The fork's `drivers/pmr171/pmr171_mainview_glue.c`, `firmware/mainview/`, `tools/panelsim/compare.py`; in UHSDR, by function, where the encoder boxes are drawn (`UiDriver_DisplayEncoder*`) and the split display.

## What to do

0. **panelsim first:** the checks on `42273ce` / fork `0d7a97f7` still pass only 3 of 9 scenes: main, lsb, battery, fm and the rest fail with 4664 errors, the first "pixel sent into the empty window (65525, 4, 16, 39)", a window starting at x -11 beside the big frequency. Find it and fix it; every scene passes.
1. **Encoder boxes off:** UHSDR's encoder boxes no longer draw on the main screen; the big frequency is drawn whole as `bigFreq`. Their values come back in `ui-keys`' panels, so leave a hook, not a second copy.
2. **Meter choice and the strip's right:** the VFO line's right shows the S-label, the dBm reading or "13.1 V  0.4 A" (supply volts and current) by a meter choice, S units by default, as `vfoLine`. A function to step the choice, for `ui-keys` to put on PWR short. Volts leave the strip. The strip's right is the clock only when a real time is known (a running RTC), else blank; never a made-up time.
3. **Split:** as the mockup: the big frequency is RX, the VFO line reads "TX B <freq>" in amber, and the spectrum's TX mark as `drawSpec`. No UHSDR RX/TX lines.
4. **Waterfall:** `PAL` and its level mapping so a normal band looks like the mockup's (not near black); the centre line in the mockup's colour.
5. **Spectrum labels:** the dBm reference and the edge frequencies inside the spectrum, as `drawSpec`.
6. **Pictures:** `tools/panelsim/check.py` passes every scene; `compare.py` for each main scene; look at each and list every visible difference left.
7. **Report:** rewrite `docs/reports/main-view.md`, at most 40 lines: across the three jobs, what's done with commits and tests, the text table, the differences left, the picture paths, the checks, Next.

## Leave alone

No device calls. No TX path, `firmware/txpolicy/`, `firmware/expander/`, the band path, config ids, key handling (`ui-keys` does it), `pmr171_lights_glue.[ch]` (`key-light` is changing it). Never write the serial EEPROM or flash sectors 0, 14 or 15. Commit nothing from `vendor/` or `swd/`.

## Checks

On the final commits, one run: `setsid nohup tools/job-checks.sh . >/dev/null 2>&1 & echo $!`, then wait on that pid in one call (`timeout 590 tail --pid=<pid> -f /dev/null; cat build/job-checks.txt`, again if it is still running). It runs `make -C firmware check test`, the panelsim check, the SWD tests, and `firmware-pmr171` then `firmware-pmr171-rx`, each build waiting its turn. If its builds are still queued after two waits, hand back with the pid and `build/job-checks.txt`; the coordinator finishes them. Warnings within `tools/warnings-baseline`, or the report names each new one; the layout, EEPROM, pin and bool-order checks pass.

## Done when

Branch `main-view` is pushed in both repositories with the checks passing (the worktrees and base commits are in the start message). Hand back at most 8 lines.
