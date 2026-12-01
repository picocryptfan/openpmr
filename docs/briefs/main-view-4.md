# main-view-4: the main screen's drawing differences left by main-view-3

Agent: pmr171-dev, Opus high (code that runs on the radio). Call budget 40, hard (room for the checks run): about 4 for reading, 24 for code and pictures, 6 for the checks, the last 6 for the report. Items are in priority order: if calls run short, the last ones go undone. Written 1 Dec 2026 04:02 UTC by the coordinator. Building lane, both repositories. Carries on branch `main-view` in its worktrees `~/Work/pmr171-wt/main-view` and its `uhsdr/` (main `f0ac501`, fork `4a8c635b`).

## Why

The owner, 1 Dec 2026: "I want it exactly as you showed me in the artifact. We will test from there". `main-view-3` left five differences (`docs/reports/main-view.md` § Differences left and Next).

## Before the first edit

main-view-3's checks (pid 2299410) are still building from these worktrees. Read first; before any edit, wait for it: `timeout 590 tail --pid=2299410 -f /dev/null` (again if still running). Don't touch `build/job-checks.txt` until then.

## Read only

- `docs/reports/main-view.md`, whole (short).
- `docs/screen-mockup.html`, by name: `C`, `PAL`, `drawSpec`, `drawWf`, `vfoLine`.
- The fork's `drivers/pmr171/pmr171_mainview_glue.c`, `firmware/mainview/`; in `drivers/ui/ui_spectrum.c`, by function, the waterfall palette and level mapping, the kHz scale row, the bandwidth bar and the TX marker.

## What to do

1. **Waterfall:** the mockup's `PAL` and its level mapping, so a normal band looks like the mockup's, not near black; the centre line in the mockup's colour.
2. **Spectrum labels:** the dBm reference (`-30 dBm`) and the edge frequencies inside the spectrum, as `drawSpec`; UHSDR's kHz row under the trace and its blue bandwidth bar go, the passband marked as the mockup marks it.
3. **Split TX mark:** the mockup's red triangle and `TX` in place of UHSDR's amber line.
4. **VFO line:** `B` / `TX B` starts at x 4 with one space, as `vfoLine`; no blank 100 MHz cell.
5. **Background** the mockup's `#0a0a09` (nearest RGB565) if UHSDR's colour handling allows without touching other screens; else say why not.
6. **Pictures:** `tools/panelsim/check.py` passes every scene; `compare.py` for each main scene; list every visible difference left. Check the fm scene's volt region in `check.py` still means something now volts left the strip.
7. **Report:** update `docs/reports/main-view.md` (at most 40 lines): what this job did with commits, the differences left, the checks, Next.

## Leave alone

No device calls. No TX path, `firmware/txpolicy/`, `firmware/expander/`, the band path, config ids, key handling and the key line (`ui-keys` has them), `pmr171_lights_glue.[ch]`. Never write the serial EEPROM or flash sectors 0, 14 or 15. Commit nothing from `vendor/` or `swd/`.

## Checks

On the final commits, one run: `setsid nohup tools/job-checks.sh . >/dev/null 2>&1 & echo $!`, then wait on that pid in one call (`timeout 590 tail --pid=<pid> -f /dev/null; cat build/job-checks.txt`, again if it is still running). If its builds are still queued after two waits, hand back with the pid; the coordinator finishes them. Warnings within `tools/warnings-baseline`, or the report names each new one; the layout, EEPROM, pin and bool-order checks pass.

## Done when

Branch `main-view` is pushed in both repositories with the checks passing. Hand back at most 8 lines.
