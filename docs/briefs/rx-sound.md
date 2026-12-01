# rx-sound: image H's muffled receive, and the screen faults in the owner's photo

Agent: pmr171-dev, Opus high (code that runs on the radio). Call budget 55, hard (room for the checks run): about 8 for reading, 33 for code, tests and pictures, 6 for the checks, the last 8 for the plan and the report. Items are in priority order: if calls run short, the last ones go undone. Written 1 Dec 2026 15:05 UTC by the coordinator. Building lane, both repositories. Worktrees and base commits in the start message: `master` and fork `pmr171` with `rx-fix`, `ui-fix` and `fonts` merged.

## Why

Image H (`rx-fix` and `ui-fix` merged) went on the radio at 14:46 UTC after a stock restore. The band path now applies and signals show. The owner, 14:58 UTC: "There's a blue rectangle that doesn't go away on the screen and the waterfall still shows black when the frequency moves. There seems to be signal but something is off. It sounds underwater and I can't hear anything like its stuck in cw or something". Their photo, local only (look at it, never commit it): `/home/user/.claude/uploads/8d7d82b5-9f75-4cd0-9e47-6a4934651816/c308bdbe-image.jpg`. The strip reads `LSB 300 AGC-S NR+NB` at 7.074.500: a 300 Hz filter with noise reduction and blanker on, which sounds like this. Nobody chose them: UHSDR's loader takes `ts.dsp.active` as any byte 0-255 (`ui_configuration.c`), the same way it kept the filter model 0xFF that `rx-fix` found (`docs/reports/rx-fix.md`).

## Read only

`docs/reports/rx-fix.md`, `docs/reports/ui-fix.md`, `docs/reports/main-view.md`, `docs/reports/fonts.md`; `docs/stock-firmware.md` for the stock's defaults (filter widths per mode, NR, NB, AGC, the mode chosen per band). In the fork: `drivers/ui/ui_configuration.c` (the config table and its loader), where the PMR-171's settings store is read (sectors and the record check), `pmr171_mainview_glue.c`, and UHSDR's spectrum and waterfall drawing (`ui_spectrum.c`).

## What to do

1. **Where the settings come from:** after a stock restore (sectors 10-13 back to the stock's) and our image's first start, what does the loader read for each setting, and from which bytes? Say whether our store's record check passes on the stock's data. Fix it so a store without our own valid record gives every setting its default, all at once (not one range check per setting), and the defaults sound right: the stock's SSB, CW, AM and FM filter widths, NR and NB off, the stock's AGC. Host test where the loader can be built; else say so. Add the loaded mode, filter width, `ts.dsp.active` and AGC mode to `pmr171_diag` and the `diag` row's decode, so the next device read shows them.
2. **A 1 MHz step:** the owner, 1 Dec 2026 15:00 UTC: "We need a 1000khz step as well". `uk_steps` gains 1 MHz after 100 kHz (`UK_STEPS` 7), the knob press cycles through it, the underline sits under the MHz digit and the label reads "1 MHz", as the mockup's `STEPS` (updated by the coordinator). Host test.
3. **The spectrum as the mockup's `drawSpec`:** the owner, 15:03 UTC: "the display above the waterfall is just a gray outline on the black screen. I want a sharper outline with a grey shading inside like in the artifact". The panel colour behind it, the quarter grid in `C.faint`, the fill under the trace (the mockup's `C.fg` at 12 % over the panel, as one blended colour), the trace in `C.fg` with smooth edges (the neighbouring pixel blended by coverage), the passband as the amber shade at 55 % (this replaces the blue box), the centre line in `C.amb`. The owner, 15:05 UTC: "divy the waterfall and spectrum into thirds, 2/3 waterfall, 1/3 spectrum": the spectrum takes one third of the space between the VFO line and the key line (or the bottom), the waterfall the rest, computed from the layout so later moves keep it (the mockup's `vMain`, updated). The owner, 15:08 UTC: "Theres a few pixels of unused screen as well at the bottom of the waterfall": the waterfall runs to the screen's last row; the key line draws over its bottom 12 rows while shown, and those rows come back when it goes, with no clear of the rest. Picture beside the mockup's.
4. **The screen faults in the photo**, each found in panelsim first (a scene that tunes by several steps, changes the step and opens and closes the band list), then fixed: the light blue box in the spectrum that stays, if item 3 hasn't removed it; the amber block after the VFO B frequency and the amber box near "STEP" and the meter (fills in the wrong colour or place since `ui-fix`'s in-place redraws?); the waterfall's black where its lines shift on tuning (fill with the line's noise-floor colour, never black, or don't shift: say which and why); the centre line's place and colour against the tuned frequency, as the mockup's `drawSpec`.
5. **Mode by band:** when the band list or a typed frequency changes band, the mode the stock picks there (`docs/stock-firmware.md`); where it says nothing, LSB below 10 MHz and USB above, FM on 2 m and 70 cm.
6. **Plan** in `docs/device-runs.md`: after the next flash, a `diag` read at the first start, then the owner listens on 40 m LSB and 20 m USB, and steps the knob through 1 MHz.
7. **Report** `docs/reports/rx-sound.md`, at most 40 lines: each item with its commits and tests, the pictures, the warnings, Next.

## Leave alone

No device calls. No TX path, `firmware/txpolicy/`, `firmware/expander/`, the band path's tables. The panels (`ui-panels` is drawing them in parallel; keep out of its new files). Never write the serial EEPROM or flash sectors 0, 14 or 15. Commit nothing from `vendor/` or `swd/`.

## Checks

On the final commits, one run: `setsid nohup tools/job-checks.sh . >/dev/null 2>&1 &`, then find its pid with `pgrep -n -f 'job-checks.sh \.'` (not `$!`, which is setsid's) and wait on it in one call (`timeout 590 tail --pid=<pid> -f /dev/null; cat build/job-checks.txt`, again if it is still running). If its builds are still queued after two waits, hand back with the pid and `build/job-checks.txt`; the coordinator finishes them. Warnings within `tools/warnings-baseline`, or the report names each new one; the layout, EEPROM, pin and bool-order checks pass.

## Done when

Branch `rx-sound` is pushed in both repositories with the checks passing. Hand back at most 8 lines.
