# js8-screen: JS8's own screen, in the mockup and on the radio

Agent: pmr171-dev, Opus high (code that runs on the radio). Call budget 34, hard: about 5 for reading, 20 for code, tests and pictures, 4 for the checks, the last 5 for the report. Written 1 Dec 2026 23:20 UTC by the coordinator. Both repositories, no ARM builds (the coordinator builds the image), no device calls. `js8-link` runs beside you on `firmware/js8/`, `firmware/oproto/` and the link half of `pmr171_js8_glue.c`: keep your change to that file to the screen's data calls.

## Why

`js8-rx` (report `docs/reports/js8-rx.md` on its branch) put JS8 receive on the radio, but with JS8 on, the radio shows the FT8 view, empty and labelled FT8. The mockup (`docs/screen-mockup.html`, the owner's: "exactly as you showed me in the artifact") has no JS8 view yet; its FT8 view says "FT8, FT4, JS8".

## Start

Your branch starts from `js8-rx` (both repositories). First merge `ui-fix-3` into it in both (`git merge --no-ff origin/ui-fix-3`; the text and FT8 screens changed there).

## Read only

`js8-rx.md`, `docs/reports/js8-host.md` (the station tables: activity, heartbeat, inbox), `docs/reports/ui-fix-3.md`. In the fork, by function: the FT8 screen in `pmr171_uimodes_glue.c`, `pmr171_js8_glue.[ch]`, `pmr171_font.h` (P171 Mono sizes). The mockup's FT8 view (by name, not the whole file). `tools/panelsim/` (`check.py`, `scene.c`, `compare.py`, `tools/mockup-shot.js`).

## What to do

1. **Mockup:** a JS8 view in `docs/screen-mockup.html` in the FT8 view's form: the same strip (with the submode), the decode list, the activity list and the messages to our callsign, and the key line with only what receive does.
2. **Radio:** the same view in a file of its own (`pmr171_js8_ui.c`), shown when the mode setting is JS8 (ids 523 values 3-6) in place of the FT8 view, P171 Mono, the mockup's colours. Keep the hook in `pmr171_uimodes_glue.c` small.
3. **Pictures:** a panelsim `js8` scene with a few decodes; `check.py` (detached, no time cap: `setsid -w nohup ... & echo $!`, waited with `timeout 590 tail --pid`), `mockup-shot.js` for the new view, `compare.py`; look at the picture yourself and list what differs.

## Leave alone

`firmware/js8/`, `firmware/oproto/`, the link messages, the text and FT8 screens beyond the hook, `ui_spectrum.c`, `ui_lcd_hy28.c`, the panel DMA, the store, `firmware/txpolicy/`. No TX path. Never the serial EEPROM or flash sectors 0, 14 or 15. Commit nothing from `vendor/` or `swd/`, no PNGs.

## Checks

On the final commits: panelsim `check.py` all scenes pass. The ARM syntax check doesn't work outside the build (board defines): the coordinator's image build is the compile.

## Report

`docs/reports/js8-screen.md`, at most 25 lines: each item with commits, what still differs, Next. Branch `js8-screen` pushed in both repositories. Hand back at most 5 lines.
