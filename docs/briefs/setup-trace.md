# setup-trace: the stock's setup screens and the calibration ids we don't import yet

Agent: pmr171-dev, Opus high. Call budget 50, hard: about 10 for the screen and its levels, 20 for the ids, 6 for what reads them, 4 for the doc, the last 10 for the checks and the report. Written 29 Nov 2026 18:21 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force. Roadmap items 12 and 13 (`docs/roadmap.md`), gap 8 of `docs/stock-firmware.md`, `docs/reports/eeprom-import.md` § Next.

## Why

Our image imports 73 of the stock's 184 calibration settings, the ones whose UHSDR meaning and range match (`docs/reports/eeprom-import.md`). The rest are stock-only or mean something else in UHSDR: ids 45-59, 387, 478-479 and 496-588, plus the touch-screen ids 392-403. Before a fork job carries them, we need each one's name, what it calibrates and what reads it. The stock edits them on a setup screen with user, agent and factory levels (`docs/reports/calib-format.md`); that screen names them. This job changes no code.

## Read only

- `docs/reports/eeprom-import.md` (all of it, about 65 lines), `docs/reports/calib-format.md` (search "setup", "0x08057038"), `docs/stock-firmware.md` § 6 and § 8 gap 8.
- `firmware/calib/` and the fork's `drivers/pmr171/pmr171_eepromcal.[ch]` on branch `pmr171` (read only: the import table, to say what each new entry would need).
- Stock image: `~/Work/pmr171-re/swd/dump-*/flash_2M.bin` from offset `0x20000`, linked at `0x08020000`, with `tools/stock-ana.sh` (STOCK_ANA_DIR=~/Work/pmr171-ana; the folder is yours alone). Start at the setup screen builder (`0x08057038`, from calib-format), its key path and item list, and the readers of each id's RAM copy (the cache at `0x2405d994`).

## What to change

Worktree `~/Work/pmr171-wt/setup-trace`, branch `setup-trace` here; the fork is not changed and nothing is built (the coordinator makes the worktree and sets the commit identity).

1. The setup screen: the key path that opens it, the levels (user, agent, factory) and which items each level shows. Say in words how a level is reached; no access code values in the repository.
2. For each id in 45-59, 387, 478-479 and 496-588: the item's name on the screen, range, step and default (from the descriptor), what it calibrates and what reads it (a power table for a band or a range above 6 m, a BK4819 or PLL setting, a meter scale, unknown). Evidence and confidence per id or group; "unknown" is an answer. Confirm 392-403 are touch-screen only and unused on this board.
3. For each: carry (a new import entry onto an existing UHSDR id or a new config id), map onto a UHSDR field with a conversion, or leave out, with the reason. TX-side ids (power, bias, ALC): describe only, the same three choices, and name them TX-side.
4. `docs/stock-firmware.md` § 6 and gap 8: the setup screen and the calibration items in our own words.

## Leave alone

No device, no `openocd`, no flashing, no builds. `firmware/`, `pmr171/`, the fork, `docs/hardware-reference.md`, `docs/install.md`. Every TX-side setting: describe, change nothing. Commit nothing from `vendor/` or `swd/`, no stock disassembly or byte dumps, no copied tables, no values from this unit (no calibration values from the flash backup or the EEPROM copy; descriptor defaults and ranges from the code are fine).

## Checks

- `make -C firmware check test` unchanged.
- Run anything that can loop under `timeout`. Before handing back, list the processes in your worktree and stop yours by pid.
- Small commits, plain one-line messages, no trailers; push each (`git push -u origin setup-trace` the first time).
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.
- Running record: write `docs/reports/setup-trace.md` at your first commit and keep it current (findings with evidence and confidence, the id table, a Next line with the exact next step). Commit it docs-only and push it in the same command as each commit, inside a command you run anyway, never a call of its own. A usage limit can stop you without warning, and the next job carries on from your last push.

## Done when

The checks pass on the final commit. Report at `docs/reports/setup-trace.md` (at most 70 lines): commits, the screen and its levels, the id table (id or group, name, what it calibrates, reader, choice, confidence), the import entries the next fork job adds (whole), what a device run would confirm, Next.

## After

The coordinator merges `setup-trace`, writes the import job from its list, then the next item in `STATUS.md` § Pick up here.
