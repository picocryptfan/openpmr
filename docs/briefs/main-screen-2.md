# main-screen-2: the main screen's scenes pass in the panel simulator, with the spectrum and the scene settings on screen

Agent: pmr171-dev, Opus high. Call budget 60, hard: keep the last 10 for the checks and the report. Written 28 Nov 2026 02:20 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force. Roadmap item 7 (`docs/roadmap.md`). Carries on from `docs/briefs/main-screen.md`, whose agent stopped at its budget.

## Why

main-screen got all of UHSDR's `ui_driver.c` drawing in the panel simulator (the firmware's own compiler, run under `qemu-arm-static`), but its three new scenes fail the check, and the pictures show gaps. Later UI work (release 0.4) is checked picture by picture, so the scenes have to pass and show what they claim.

## Read only

- `docs/reports/main-screen.md` (29 lines) and `tools/panelsim/README.md`: how it runs, the stubs, Next.
- `tools/panelsim/check.py`, `mainbuild.py`, `main/sim_main.c`, `main/stubs.c`, `main/host.c`; the recorder (`sim.c`) where the errors come from.
- Fork code where a fault leads: `drivers/ui/lcd/ui_lcd_hy28.c` (the ST7789V path), `drivers/ui/lcd/ui_spectrum.c`, `drivers/ui/ui_driver.c` (open by function, never whole: 7653 lines).

## What the code does now (coordinator's run on `def6c14`)

- `check.py`: `boot` and `test` pass; `main`, `lsb` and `battery` fail with "byte sent with the panel select high" and "pixel past the end of window (308, 319, 140, 151)"; it prints only the first 10 errors per scene. All three send 6436 commands.
- `build/panelsim/main.png` draws the full layout (meters, mode, filter, buttons) but: the spectrum and waterfall area is empty; the large frequency reads 28,400,000 while the small one reads 14.200.000, and the band labels say 20m and Bnd60m; the voltage reads "--.- V". `battery.png` is byte-identical to `main.png`, so the 9.0 V setting doesn't reach the screen; `lsb.png` differs.

## What to change

Same worktree and branches: `~/Work/pmr171-wt/main-screen`, branch `main-screen` here, the fork at its `uhsdr/` on branch `main-screen` (commit identity set). Pull nothing; carry on from `def6c14`.

1. Find the first byte sent with the select high and the write past the window (gdb on the qemu run, or a trace from the recorder), and fix the cause: the recorder if it models the bus wrongly, the fork if its ST7789V path does (a fork fix in its own small commit, behind `PMR171_BOARD`, upstream targets unchanged, and it must hold on the real panel too: say why).
2. Each scene's settings reach the screen: the large and small frequency and the band agree with the scene, LSB shows LSB, the battery scene shows its voltage. Run the main loop's handlers long enough for the incremental redraws, or set the state the redraw reads.
3. The spectrum and waterfall draw the synthetic carriers: find what gates the redraw (sample buffers, ready flags, the spectrum's enable state) and feed it.
4. `check.py`: print a count of errors per scene with the first few; the area checks (frequency digits, S-meter, spectrum, waterfall hold non-background pixels where the layout puts them) shown and passing; a check that the scenes differ where their settings differ.
5. More scenes only if the budget allows: the menu open, a TX-refused message from `firmware/txpolicy/`.
6. Update `docs/reports/main-screen.md` (at most 80 lines, both jobs) and the README: what changed, what still is stubbed, and the comparison with `docs/stock-firmware.md`'s screen notes.

## Leave alone

No device, no `openocd`, no flashing. Keys, encoder, the expander bus, TX-side pins, `mchfMain`'s hardware start-up. Redesigning the screens (0.4). `firmware/` (read only), `pmr171/`. Commit nothing from `vendor/` or `swd/`.

## Checks

- `~/Work/.venv/bin/python -I tools/panelsim/check.py` passes, all scenes; 0 new warnings in fork code.
- If the fork changes: `tools/build-uhsdr.sh both` unchanged (5 and 40 warnings), `firmware-pmr171` and `firmware-pmr171-boot` pass. Start builds only through `tools/build-uhsdr.sh`; it waits while the machine is busy.
- `make -C firmware check test`.
- Small commits, plain one-line messages, no trailers; push each (`git push -u origin main-screen` in the fork the first time).
- Look at each PNG yourself before you call a scene done.
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.

## Done when

All checks pass on the final commits, and each PNG shows its scene's frequency, mode, band, voltage and a spectrum with carriers. Report as in item 6, with commits in both repositories and Next.

## After

The coordinator merges `main-screen`, then the PH7/PH8 bus and the expander driver (roadmap 8 and 10).
