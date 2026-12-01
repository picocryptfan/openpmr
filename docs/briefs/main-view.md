# main-view: our own main screen on the 320x240 panel, in pictures first

Agent: pmr171-dev, Opus high (code that runs on the radio). Call budget 45, hard: about 8 for reading, 24 for code and pictures, 6 for builds, the last 7 for docs and the report. Items are in priority order: if calls run short, the last ones go undone. Written 1 Dec 2026 01:35 UTC by the coordinator. Building lane, both repositories.

## Why

Image D put our firmware on the radio's screen for the first time. The owner, 1 Dec 2026: "Ui needs a ton of work though". What shows is UHSDR's 320x240 layout from another radio, as is, with its start-up screen naming the OVI40. Our own views are planned in `docs/screen-plan.md` and not built. The owner's list of what bothers them most, if they send one, is added under Owner's list below and comes first.

## Owner's list

The owner, 1 Dec 2026, on image D's screen (UHSDR's layout): "mainly its impossible to navigate". On the mockup (`docs/screen-mockup.html`, published to them): "Its fucking gorgeous". The mockup is the target, as it is: "I want it exactly as you showed me in the artifact. We will test from there" (the owner, 1 Dec 2026). Their other notes were about UHSDR's old layout, not the mockup ("I was referring to the old ui. Not the one you perpose"):
- No buttons on the screen: none of UHSDR's F1-F5 labels. The mockup's bottom key line stays as the mockup has it (5 s after a key press, "always on" in SET).
- The TCXO "SENSOR!" box goes: the PMR-171 has no sensor UHSDR knows.
- The keys lit automatically: not this job (`key-light`).

## Read only

- `docs/screen-mockup.html`: its canvas is the panel's 320x240 at 3x, so its script gives positions, sizes and colours in panel pixels (`strip`, `bigFreq`, `sMeter`, `vfoLine`, `drawSpec`, `drawWf`, `drawBar`, the colour object `C`). Where it and screen-plan differ, the mockup wins. Fonts: the nearest UHSDR has.
- `docs/screen-plan.md`: Common frame, 1. Main, What UHSDR's layout code gives, What panelsim renders.
- `docs/reports/panel-ui.md`, `docs/reports/main-screen.md`, `docs/reports/keys.md` (Stock facts, Defaults chosen), `tools/panelsim/README.md`.
- In the fork (`uhsdr/mchf-eclipse/`), by function: `drivers/ui/lcd/ui_lcd_layouts.c` (the 320x240 layout), `drivers/ui/ui_driver.c` (where the main screen draws), `drivers/ui/ui_spectrum.c` (the spectrum and waterfall areas), UHSDR's start-up screen and its warnings (search `Boot Delay`).

## What to do

1. **Main view:** the mockup's main screen exactly, pixel for pixel where UHSDR's drawing allows (screen-plan view 1 and the common frame) on UHSDR's LCD layer: the status strip, the main frequency and S-meter, VFO B or split with the step and the meter in numbers, a 60 px spectrum with the passband marked, a 116 px waterfall, the key labels. Positions in a layout table of ours keyed by the model id and board variant (as the receive filters are), so the TBR-119 and Q900 can differ later. UHSDR's drawing code is reused; what moves is where things go and what's left off.
2. **Pictures:** the mockup's main screen rendered to PNG at 320x240 in headless Chromium (`tools/web-smoke.js` shows how), and panelsim scenes of ours beside it, with every visible difference listed in the report. Scenes, in both: the main view in USB, LSB and FM, one with a strong signal on the spectrum, and one with split on. PNGs in `build/panelsim/` (gitignored); list their paths in the report.
3. **Start-up screen:** our name and version in place of the OVI40's. The PMR-171's expected conditions (no EEPROM, PA bias 0 in the receive-only image) shown as one quiet line or not at all, with no boot delay for them; anything unexpected still shown and still delays. A panelsim scene of it.
4. **Report** `docs/reports/main-view.md`, at most 40 lines: each item with commits and tests, what screen-plan asked for that isn't done and why, the picture paths, Next (the other views in screen-plan order).

## Leave alone

No device calls. No TX path, `firmware/txpolicy/`, `firmware/expander/`, the band path, config ids. Never write the serial EEPROM or flash sectors 0, 14 or 15. Commit nothing from `vendor/` or `swd/`.

## Checks

On the final commits: `make -C firmware check test`; `~/Work/.venv/bin/python -I tools/panelsim/check.py`; `tools/build-uhsdr.sh firmware-pmr171`, then `firmware-pmr171-rx`, one at a time, each after `p=$(pgrep -o -f '^[^ ]*bash [^ ]*build-uhsdr\.sh') && timeout 1500 tail --pid=$p -f /dev/null`. Warnings stay 37 and 37, or the report names each new one; the layout, EEPROM, pin and bool-order checks pass.

## Done when

Branch `main-view` is pushed in both repositories with the checks passing (the worktrees and base commits are in the start message). Hand back at most 8 lines.

## After

This is the first of four UI jobs, one at a time, each its own brief: `main-view`; `ui-keys` (the mockup's key maps on the radio's keys, its panels, the band list, the typed frequency, sleep); `ui-apps` (the apps grid, SET, links, VSWR, the linked view); `ui-modes` (the text and FT8 home screens on the decoders we have). Leave the hooks they need. The coordinator checks the pictures against the mockup; the owner tests on the radio once `ui-keys` is in, each flash with their OK in the thread.
