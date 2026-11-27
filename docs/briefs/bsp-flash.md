# bsp-flash: a PMR-171 flash layout for the UHSDR fork, behind the stock bootloader

Agent: pmr171-dev, Opus high. Call budget 50, hard: keep the last 10 for the checks and the report. Written 27 Nov 2026 by the coordinator; revised 27 Nov 2026 18:33 UTC for the remotes and worktrees. Owner's decisions: `STATUS.md` § Decisions in force.

## Why

The radio's own bootloader jumps to an app at `0x08020000`; upstream UHSDR H7 links at `0x08060000` and keeps its config in flash sectors that, on this radio, hold the stock app or the unit's calibration. Before anything can boot, the image has to fit the radio's layout and must never touch the bootloader or calibration. Before: `docs/reports/2026-11-27-uhsdr-h7-baseline.md`, `docs/reports/cat-glue.md`.

## What the code does now

- `uhsdr/` branch `pmr171` at `b5cfb621`: flag `-DPMR171_CAT` (Makefile block). `tools/build-uhsdr.sh firmware-pmr171` builds it; upstream targets unchanged.
- Upstream H7: bootloader `0x08000000` 128 KB (`linker/arm-gcc-link-bootloader_h7.ld:6`), app `0x08060000` (`linker/arm-gcc-link_h7.ld:5`). Find where the firmware keeps its config in flash on H7 and which sectors that uses (search the storage driver by symbol; the bootloader's sector table is `src/bootloader/flash_if.c:40-70`).
- Stock flash use, from the SWD backup (128 KB sectors): 0 bootloader; 1-9 app, `0x08020000` to `0x08133480`; 10-13 (`0x08140000`-`0x081BFFFF`) fully erased; 14-15 (`0x081C0000` on) config and calibration.

## What to change

Worktree `~/Work/pmr171-wt/bsp-flash`, branch `bsp-flash` (this repo, from `origin/master`), with the fork at its `uhsdr/` on branch `bsp-flash` (from `origin/pmr171`, `b5cfb621`). The coordinator makes both before you start; build with that worktree's `tools/build-uhsdr.sh`.

1. A board flag (your name for it, e.g. `-DPMR171_BOARD`) that selects a new linker script: app at `0x08020000`, at most sectors 1-9, and the vector table offset set to match (`VTOR`, wherever upstream sets it for H7).
2. With the flag on, UHSDR's flash config store moves into sectors 10-13. It must be impossible for the firmware to erase or program sectors 0, 14 or 15: one guard in the lowest flash erase/program path that refuses those addresses, compiled in with the flag.
3. `tools/check-pmr171-layout.sh <elf>`: fails unless every loadable section lies in `0x08020000`-`0x0813FFFF`, the reset vector points inside it, and the config store's addresses lie in sectors 10-13. `build-uhsdr.sh firmware-pmr171` adds the board flag and runs the check.

## Leave alone

TX gating and band limits (a later job, with the owner's opt-in lock settings). Pin maps, display, RF control, the bootloader. No device: nothing near the radio or `openocd`. Whether the stock bootloader checks the app before jumping is unknown: note it in the report, don't solve it.

## Checks

- `tools/build-uhsdr.sh both` unchanged from the baseline (5 and 40 warnings); `tools/build-uhsdr.sh firmware-pmr171` passes with the layout check; `make -C firmware check test`.
- A negative test of the layout check: it fails on the upstream `fw-i40h7.elf`.
- Small commits, plain one-line messages, no trailers; push each, in both repositories (`git push -u origin bsp-flash` the first time). Your rules file is a line behind the working guide's `templates/agent.md`: read its "Stop a process" line before stopping anything.

## Done when

All checks pass on the final commits. Report at `docs/reports/bsp-flash.md` (at most 80 lines): commits in both repositories, the final memory map, where the config store lives and how the guard works, Next.

## After

The coordinator merges `bsp-flash` into `master` here and `pmr171` in the fork, then the pin-map job.
