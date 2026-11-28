# main-screen: UHSDR's main screen and spectrum drawn in the panel simulator

Agent: pmr171-dev, Opus high. Call budget 70, hard: keep the last 10 for the checks and the report. Written 28 Nov 2026 01:52 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force. Roadmap item 7 (`docs/roadmap.md`), groundwork for 0.4 (modern display).

## Why

Release 0.1 shows UHSDR's own screens on the PMR-171 panel, and release 0.4 redesigns them. Both need a way to see the real UI code draw without the radio. panel-ui put the LCD layer in a host simulator; this job adds UHSDR's main screen (frequency, mode, meters, the spectrum and waterfall) on top of it, with the radio's state held in stubs, so later UI work can be checked picture by picture.

## Read only

- `docs/reports/panel-ui.md` § Simulator, § Scenes and checks and § What the main screen needs next; `tools/panelsim/README.md`, `tools/panelsim/check.py` and `sim.c` headers, `tools/panelsim/stub/`.
- Fork, branch `pmr171`: `mchf-eclipse/drivers/ui/ui_driver.c` (`UiDriver_Init` at line 901, `UiDriver_CreateDesktop` at 1832, `UiDriver_SpectrumChangeLayoutParameters` at 782, `UiDriver_StartUpScreenInit` at 5995), `drivers/ui/lcd/ui_spectrum.c` (find `UiSpectrum_Init` and the redraw), `drivers/ui/lcd/ui_lcd_layouts.h:142-151` (`LcdLayout`, `LcdLayout_320x240`). Open each where you use it; don't read `ui_driver.c` whole (7653 lines).

## What the code does now

- `python -I tools/panelsim/check.py` builds `ui_lcd_hy28.c` and the ST7789V code on the host with stubs and checks two scenes, `boot` and `test`, writing PNGs to `build/panelsim/`.
- Nothing above the LCD layer runs in the simulator.

## What to change

Branch `main-screen` from `origin/master`, worktree `~/Work/pmr171-wt/main-screen`, with the fork at its `uhsdr/` on branch `main-screen` from `origin/pmr171` only if a fork change is needed (the coordinator makes both and sets the commit identity).

1. A third scene, `main`: UHSDR's main screen drawn by the real `ui_driver.c` and `ui_spectrum.c` for the 320x240 layout, with UHSDR's default settings, a fixed frequency and mode, and a synthetic spectrum (a few carriers over noise) run through enough frames to fill part of the waterfall. Stubs stand in for the audio and DSP state, the radio management calls, the menu, the RTC, the config store and anything that touches hardware; each stub returns a fixed value and is listed in the README. If the whole of `ui_driver.c` won't link with a reasonable stub set, build the smallest screen-only part that does and say what blocked.
2. More scenes if they come cheap: a second mode or band, the menu open, a low-battery or TX-refused message (the TX policy's reasons, `firmware/txpolicy/`).
3. `check.py` gains the new scenes: exit 0 only when every write stays inside the frame, the frequency digits, the S-meter and the spectrum and waterfall areas hold non-background pixels where the layout puts them, and the earlier scenes still pass. PNGs to `build/panelsim/`.
4. Any fork change needed to build for the host (a missing include guard, a hardware call that should sit behind the board flag) goes in its own small commit, upstream targets unchanged.
5. `tools/panelsim/README.md`: the scenes, the stubs, how to add a scene.

## Leave alone

No device, no `openocd`, no flashing. Keys, encoder, the expander bus, TX-side pins and `mchfMain`'s hardware start-up. Redesigning the screens (0.4). `firmware/` (read only), `pmr171/`. Commit nothing from `vendor/` or `swd/`.

## Checks

- `~/Work/.venv/bin/python -I tools/panelsim/check.py` passes, all scenes, 0 host warnings in fork code (stubs may warn, list them).
- If the fork changes: `tools/build-uhsdr.sh both` unchanged (5 and 40 warnings), `firmware-pmr171` and `firmware-pmr171-boot` pass; start builds only through `tools/build-uhsdr.sh`, which waits for other builds on the machine.
- `make -C firmware check test`.
- Small commits, plain one-line messages, no trailers; push each (`git push -u origin main-screen` the first time, in each repository you change).
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.

## Done when

All checks pass on the final commits. Report at `docs/reports/main-screen.md` (at most 80 lines): commits, what runs for real and what is stubbed, the scenes and what the check tests, what the panel shows that the stock screen shows and what it lacks (compare with `docs/stock-firmware.md`'s screen notes), Next.

## After

The coordinator merges `main-screen`, looks at the PNGs, then the PH7/PH8 bus and the expander driver (roadmap 8 and 10).
