# ui-pictures: the apps grid and the mode screens beside the mockup

Agent: pmr171-dev, Sonnet high (host pictures and a list of differences, no firmware change). Call budget 24, hard: about 5 for reading, 13 for scenes and pictures, the last 6 for the report. Written 1 Dec 2026 21:25 UTC by the coordinator. Main repository's `tools/panelsim/` and `tools/mockup-shot.js` only; the fork read only. Worktree and base in the start message (branch `ui-pictures`, cut from `ui-modes`, which holds `ui-apps` too).

## Why

The owner wants the screens "exactly as you showed me in the artifact" (`docs/screen-mockup.html`). `ui-apps` and `ui-modes` built seven new screens and ran out of calls before their pictures (`docs/reports/ui-apps.md`, `docs/reports/ui-modes.md`, each lists what it knows differs). Pictures now find the differences on the host, before the owner spends radio time on them.

## Read only

`tools/panelsim/README.md`, `check.py` (how a main scene is set up and run, `MAIN_SCENES`), `compare.py`, `tools/mockup-shot.js`. In the fork, how each screen is entered: `pmr171_uiapps_glue.c`, `pmr171_uimodes_glue.c`, `pmr171_uikeys_glue.c` (search the entry functions only).

## What to do

1. **Scenes:** panelsim scenes for the apps grid, SET, Links, VSWR, the linked view, the text screen (CW, made-up decoded text and WPM) and the FT8 screen (made-up decodes, a fixed UTC). Enter each the way the radio does (its key events or entry function), with stubs only where the host lacks the source. Add them to `check.py` as scenes that must draw, with no colour manifest yet.
2. **The mockup's side:** `tools/mockup-shot.js` for the same screens, then `compare.py` side by side (extend its `SCENES`).
3. **Differences:** for each screen, every difference you see, ranked by how much it shows: layout and position, text and size, colour, missing parts, extra UHSDR draws over the screen.

## Leave alone

No firmware or fork changes: list what's wrong, a later job fixes it. No device calls. Commit nothing from `vendor/` or `swd/`, and no PNGs (they're build outputs in `build/panelsim/`).

## Checks

`~/Work/.venv/bin/python -I tools/panelsim/check.py | tail -3`: the old 9 pass and the new scenes draw. No ARM builds.

## Report

`docs/reports/ui-pictures.md`, at most 40 lines: the picture paths, each screen's differences in order, commits, Next. Push branch `ui-pictures`. Hand back at most 5 lines.
