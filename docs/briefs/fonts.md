# fonts: the mockup's font on the radio, with smooth edges

Agent: pmr171-dev, Opus high (code that runs on the radio). Call budget 50, hard (room for the checks run): about 5 for reading, 30 for the tool, the drawing and pictures, 6 for the checks, the last 9 for the report. Items are in priority order. Written 1 Dec 2026 14:12 UTC by the coordinator. Worktrees and base commits in the start message.

## Why

The owner, 1 Dec 2026 14:10 UTC, on image G's screen: "All of it could be sharper. Like on the artifact". The panel's start-up values already match the stock's (gamma, voltages, frame rate: image G's `diag`), so the softness is our drawing: UHSDR's bitmap fonts, made for other screens, some scaled. The mockup (`docs/screen-mockup.html`) draws every string with `T()` in IBM Plex Mono at a few sizes and weights, antialiased, on the panel's 320x240 grid.

## Read only

The mockup's script by name: `T`, `tw`, `MONO`, and each `T(` call's size and weight (list them). `docs/reports/main-view.md`; the fork's `pmr171_mainview_glue.c` and UHSDR's text call it uses (`UiLcdHy28_PrintText*` or the like); `tools/panelsim/` (how it renders text, `compare.py`).

## What to do

1. **Font tables:** a script under `tools/fonts/` that renders IBM Plex Mono (the OFL release from IBM's GitHub, a pinned version, its SHA-256 in the script; downloaded into its own folder under `build/`, never run from there) with FreeType at each size and weight the mockup uses, into 4-bit alpha glyph tables (C source): ASCII 32-126 and the few symbols the mockup draws. The licence reserves the name Plex for the font, so ours gets a name of its own; IBM's copyright line and the OFL text go beside the tables. Report the tables' flash size; keep it under 64 KB.
2. **Drawing:** a text routine in the fork that blends each glyph's alpha between the text colour and the background colour it is given, in RGB565, writing each glyph's window once: no clear first, no read-back. New files only.
3. **panelsim:** renders the new routine; `compare.py` with the mockup's text at 1x beside ours, and the edges listed where they differ.
4. **Switch the main view to it:** first merge `origin/ui-fix` in both repositories (it changes the same drawing code). If `docs/reports/ui-fix.md` isn't on `origin/ui-fix` yet, hand back after item 3. Then the big frequency, the S-meter scale, the VFO line, the strip, the spectrum labels, the key line and the band list use the new font at the mockup's sizes. UHSDR's own screens (its menu) keep their fonts for now.
5. **Report** `docs/reports/fonts.md`, at most 30 lines: each item with commits and tests, the picture paths, the size, what's left, Next.

## Leave alone

No device calls. No TX path, `firmware/txpolicy/`, `firmware/expander/`, the band path, the key map. Never write the serial EEPROM or flash sectors 0, 14 or 15. Commit nothing from `vendor/` or `swd/`, and no font files other than the generated tables and the licence.

## Checks

On the final commits, one run: `setsid nohup tools/job-checks.sh . >/dev/null 2>&1 &`, then `p=$(pgrep -n -f 'job-checks.sh \.')` and wait on it in one call (`timeout 590 tail --pid=$p -f /dev/null; cat build/job-checks.txt`, again if it is still running). If its builds are still queued after two waits, hand back with the pid. Warnings within `tools/warnings-baseline`, or the report names each new one; the layout, EEPROM, pin and bool-order checks pass.

## Done when

Branch `fonts` pushed in both repositories with the checks passing. Hand back at most 8 lines.
