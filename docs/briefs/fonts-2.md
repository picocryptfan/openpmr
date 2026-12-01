# fonts-2: every text size up 1-2 px, and the rest of the screen in the new font

Agent: pmr171-dev, Opus high (code that runs on the radio). Call budget 55, hard (room for the checks run): about 6 for reading, 30 for the tables, the drawing and pictures, 6 for the checks, the last 8 for the report. Items are in priority order: if calls run short, the last ones go undone. Written 1 Dec 2026 15:08 UTC by the coordinator, started 19:46 UTC. Building lane, both repositories. Worktrees and base commits in the start message: `master` 0c56eea-or-later and fork `pmr171` 3d8b92de (everything through image K merged). Beside you: `rx-panel-dma` (the panel driver `ui_lcd_hy28.c`, and maybe `drawSpec`'s trace and centre line) and `rx-readback` (the flash store): leave those files and functions to them; in `ui_spectrum.c` change only the labels' font calls and item 3's triangle, no restructuring.

## Why

The owner, 1 Dec 2026 19:50 UTC, on image K: "when does the new font and layout take affect?" Before, 15:05 UTC: "Finally cab you increase all the font sizes 1-2 points". And at 14:10 UTC: "All of it could be sharper. Like on the artifact". `fonts` (`docs/reports/fonts.md`) made the IBM Plex Mono tables with smooth edges and moved the strip, the S-meter scale, the key line and the band list to them; the big frequency, the typed frequency, the VFO line and the spectrum labels still use UHSDR's fonts.

## Read only

`docs/reports/fonts.md`, `docs/reports/main-view.md`, `docs/reports/rx-sound.md`, `docs/reports/ui-panels.md`; `tools/fonts/`; the mockup's `T`, `tw` and each `T(` call's size (`docs/screen-mockup.html`); the fork's `pmr171_mainview_glue.c`, the panels' drawing, and UHSDR's frequency display (`ui_driver.c`) and `draw_entry`.

## What to do

1. **Sizes:** each text size up by 1 or 2 px (2 for the small ones, 9 px and under; 1 for the larger; the big frequency by 2), in the mockup's `T(` calls and in our tables alike, so the mockup stays the reference. Regenerate the tables with `tools/fonts/`, still under 64 KB. The top area stays rows 0-59, a quarter of the screen (the owner, 1 Dec 2026), with the spectrum and waterfall below it as `rx-sound` left them; the bigger sizes fit inside it. Move what no longer fits: the strip, the VFO line, the key line, the panels' rows and the band list, each kept inside 320 x 240 with nothing clipped or overlapping; list each move in the report.
2. **The rest in the new font:** the big frequency (26 px plus 2) with its step underline, the typed frequency, the VFO line and the spectrum labels, as the fonts report's Next says (a hook in `ui_driver.c`'s frequency display and in `draw_entry`), drawn over in place with no clear first.
3. **What `ui-panels` left** (`docs/briefs/ui-panels.md` items 2 and 3, `docs/reports/ui-panels.md`): the red TX triangle and the background as the mockup's `C`; the panelsim scene that opens the band list, moves a row, types a frequency and opens AF and changes it, counting fills over 500 px per change (none expected after the first draw).
4. **Pictures:** each main scene and each panel, the mockup's (with the new sizes) and ours side by side with `tools/panelsim/compare.py`, every difference listed.
5. **Report** `docs/reports/fonts-2.md`, at most 30 lines: each item with its commits and tests, the sizes before and after, the table bytes, the pictures, the warnings, Next.

## Leave alone

No device calls. No TX path, `firmware/txpolicy/`, `firmware/expander/`, the band path, config ids. Never write the serial EEPROM or flash sectors 0, 14 or 15. Commit nothing from `vendor/` or `swd/`.

## Checks

On the final commits, one run: `setsid -w nohup tools/job-checks.sh . >/dev/null 2>&1 & echo $!` (that pid lives for the whole run; never find it with pgrep), then wait on it in one call: `timeout 590 tail --pid=<pid> -f /dev/null; cat build/job-checks.txt`, again if it is still running. Builds queue behind the other jobs': if still queued after two waits, hand back with the pid; the coordinator finishes them. Warnings within `tools/warnings-baseline`, the layout, EEPROM, pin and bool-order checks pass, panelsim 9/9.

## Done when

Branch `fonts-2` is pushed in both repositories with the checks passing. Hand back at most 8 lines.
