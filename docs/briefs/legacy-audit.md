# legacy-audit: a plan to purge or rewrite every old UHSDR piece the PMR-171 build still reaches

Agent: pmr171-dev, Opus xhigh (design). Call budget 40, hard: 25 for reading and mapping, 10 for writing, 5 for the commit and report. Written 7 Dec 2026 15:34 UTC by the coordinator. Read only: no code changes.

## Why

The owner, 7 Dec 2026: "we really need to purge or rewrite every piece of the old firmware so it doesnt keep coming up and giving us problems." This week alone, old UHSDR pieces caused: the old S-meter scale drawn over Settings, the old power and SWR meters at the RX/TX switch, a receive-only key message left from the RX-only builds that blocks every TX hold, UHSDR's EEPROM type table refusing this unit's calibration, UHSDR's start-up warnings (PA bias 0), the old menu (`ui_menu.c`) behind the new Settings table, MENU's key code mapped only to the knob. Fixes keep coming one at a time; the owner wants the source of them gone.

## Start

Worktree `/home/user/Work/pmr171-wt/legacy-audit` (main 05c2f317, fork 04e75e15, today's merges). Use `arm-none-eabi-nm` and the map file of an existing ELF (`build/flash/*.elf` in the tx-enable or smeter-fix worktrees, or the `.map` from a build directory) to see what is linked; grep and read ranges for what calls it. `docs/working.md` (headings), `docs/settings-app.md` (headings), `docs/reports/smeter-fix.md`, `docs/reports/ui-fixes.md`, `docs/reports/dsp-fix.md`, `docs/reports/button-test.md` (on the button-test branch, merged into master today).

## What to write

`docs/legacy-purge-plan.md`, at most 120 lines:
1. **The map**: every UHSDR part the PMR-171 build compiles and can reach, by area (drawing and layout, meters, menus, keys and touch, start-up checks and messages, settings and EEPROM, CAT, band and frequency tables, TX path, DSP and audio, hardware drivers for mcHF and OVI40), each with its files and main functions, what calls it on the PMR-171, and one of: keep (works, tested, ours to build on: say how you know), replace (ours instead, name the replacement), remove (unreachable or unused).
2. **The guard**: how the build stops old code from coming back: for example, the old UI files compiled out under `PMR171_BOARD`, a link check that fails when a listed legacy symbol is linked, a panelsim check that nothing draws at an old layout field. Pick one and say why it's the best.
3. **The jobs**: a sequence of jobs, each one build, small, testable on the host, with its files, its tests, its risk, an estimate of bank 1 bytes freed, and what the owner checks on the radio. Order: what breaks things for users first.

No legal commentary. Plain words (`~/claude-guides/claude-style-guide/STYLE.md`).

## Rules

Builds only through `tools/build-uhsdr.sh` (it waits for the lock); copy the ELF you build to `build/flash/<job>-<fork hash>.elf` and check it exists (two jobs forgot today). No `openocd`, no radio, no USB serial port: the coordinator flashes and reads. Tests through `tools/capped.sh`, with timeouts above their length (`make -C firmware check test` takes over 15 min, panelsim over 5). Scratch under `$CLAUDE_JOB_DIR/tmp/<job>-*`. Not `STATUS.md`, `README.md`, `CHANGELOG.md`. Never commit anything from `~/Work/pmr171-re/` (stock firmware, dumps, calibration): read it, describe it in your own words, never copy values into the repository. Commit and push after each step. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Report

`docs/reports/legacy-audit.md`, at most 10 lines: the plan's file, the count per class, the guard chosen, the first three jobs. Commit the plan and the report each alone, push the branch. Hand back at most 4 lines.
