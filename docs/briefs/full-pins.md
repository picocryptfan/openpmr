# full-pins: the full firmware touches only the PMR-171 pins it should, and a build check holds that

Agent: pmr171-dev, Opus high. Call budget 70, hard: keep the last 10 for the checks and the report. Written 28 Nov 2026 02:40 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force. Roadmap item 5 (`docs/roadmap.md`): the full firmware's first run waits on this.

## Why

`firmware-pmr171` runs UHSDR's start-up with the OVI40 pin headers, and on the PMR-171 many of those pins do other things. main-screen-2 found that the touchscreen start-up (`Board_Touchscreen_Init`) makes PA9 an output and drives it high; on this board PA9 is likely a VHF/UHF TX line (`docs/pin-map.md` § TX-side pins). The boot-test image has a pin check (`tools/check-pmr171-pins.py`, an allow-list of 11 pins); the full image has none. Before the full firmware ever runs on the radio, every pin it sets up or writes must have that role on the PMR-171, or be left alone.

## Read only

- `docs/pin-map.md` § TX-side pins, § What differs from OVI40, § Pin table (search it, don't read it whole). `docs/reports/main-screen.md` § the touch finding.
- `tools/check-pmr171-pins.py` (106 lines) and the `tools/pinmap/pinmap.py` header (how it resolves setups and writes per function). `tools/build-uhsdr.sh` (the `firmware-pmr171` target, lines 70-90).
- Fork, branch `pmr171`: `mchf-eclipse/hardware/board_configs/UHSDR_UI_ovi40_config.h` and the RF board header it pairs with, `hardware/uhsdr_board.h`, `mchf-eclipse/Makefile:208-240` (the `PMR171_*` blocks), the start-up path from `main()` through `mchfMain`'s hardware init (open by function).

## What the code does now

- `tools/build-uhsdr.sh firmware-pmr171` builds the full image with `-DPMR171_BOARD` and runs the layout and EEPROM checks; nothing checks its pins.
- Fork commit `05df1a91` (branch `main-screen`, not yet merged) turns off the touchscreen probe under `PMR171_BOARD`; the touch start-up still drives PA9.

## What to change

Worktree `~/Work/pmr171-wt/full-pins`, branch `full-pins` here, the fork at its `uhsdr/` on branch `full-pins` from `origin/pmr171` (the coordinator makes both, merges `main-screen` first and sets the commit identity).

1. Inventory: run `tools/pinmap` on `build/uhsdr/fw-i40h7-pmr171.elf`. For every pin the image sets up (GPIO init, alternate function, MODER) or writes, the function that does it and when (start-up, a driver, the TX path), against the pin's role on the PMR-171 from the pin map. Verdict per pin: matches, harmless (input, or a peripheral whose pins are free on this board), or hazard. The table goes in the report.
2. Fork, under `PMR171_BOARD`: every hazard fixed at its source, in small commits: a PMR-171 pin header in place of the OVI40 one where pins differ, or the OVI40 start-up writer left out on this board. Pins whose PMR-171 role isn't known stay untouched (reset state). TX-side pins (PB1, PA9 and the rest of § TX-side pins) are never set up or driven at start-up; the TX switching path keeps them only where `docs/pin-map.md` backs the role, otherwise it is cut off from them too, and the report says what TX keying still needs. Upstream targets unchanged.
3. `tools/check-pmr171-pins.py` gains a full-image mode with its own allow-list header in the fork (`drivers/pmr171/`): it fails on any pin set up or written outside the list, on PH7 or PH8 outside the code that drives the expander bus (none yet), on any TX-side pin touched outside the TX switching function, and on any unresolved port or pin. `tools/build-uhsdr.sh firmware-pmr171` runs it. Negative test: it must fail on `build/uhsdr/fw-i40h7.elf` (copied in) and on an image with the touch start-up put back.
4. `docs/pin-map.md`: a column or note for what our full image does with each pin, kept short.

## Leave alone

No device, no `openocd`, no flashing. The boot-test image and its allow-list. New drivers (keys, encoder, the expander bus, audio, RF): later jobs widen the allow-list as they land. `firmware/`, `pmr171/`, `tools/panelsim/`. Commit nothing from `vendor/` or `swd/`, no stock disassembly or byte dumps.

## Checks

- `tools/build-uhsdr.sh both` unchanged (5 and 40 warnings), `firmware-pmr171` passes with the new check, `firmware-pmr171-boot` passes; start builds only through `tools/build-uhsdr.sh`, which waits while the machine is busy; if it gives up (exit 3), run it once more, then report it.
- `~/Work/.venv/bin/python -I tools/panelsim/check.py` still passes; `tools/pinmap/check.py`; `make -C firmware check test`.
- Small commits, plain one-line messages, no trailers; push each, in both repositories (`git push -u origin full-pins` the first time).
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.

## Done when

All checks pass on the final commits. Report at `docs/reports/full-pins.md` (at most 80 lines): commits in both repositories, the pin table with verdicts, each hazard and its fix, what the check refuses and its negative tests, what TX keying and later drivers need, Next.

## After

The coordinator merges `full-pins`, then the PH7/PH8 bus and the expander driver (roadmap 8 and 10).
