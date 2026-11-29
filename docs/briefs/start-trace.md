# start-trace: the start state after a reset, the calibration save over CAT, MESSAGE, RADIO's bus, 0x44's fields

Agent: pmr171-dev, Opus high. Call budget 40, hard: about 8 for the start state, 7 for the 0x55-0x64 save, 5 for MESSAGE, 7 for RADIO, 5 for 0x44, 3 for the doc, the last 5 for the checks and the report. Written 29 Nov 2026 18:27 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force. Roadmap items 12, 15, 17, 41 and 44 (`docs/roadmap.md`), `docs/reports/spectrum-trace.md` § Next.

## Why

spectrum-trace settled WFM, 0x39, 0x04 and 0x2C and found RADIO's chip, but ran out of calls before five smaller questions. Each one changes a fork job: the start state sets rx-config's defaults, the 0x55-0x64 save sets whether cw-cat may save calibration from CAT, 0x44's fields let cat-spectrum's follow-up answer the stock's channel summary, and RADIO's bus decides whether our broadcast FM app can share the expander bus. This job changes no code.

## Read only

- `docs/reports/spectrum-trace.md` (all of it, 50 lines: its addresses are your starting points); `docs/reports/calib-format.md` (the sector 14 channel record); `docs/reports/synth.md` (search "0x22": the receiver it saw on the PH7/PH8 bus); `docs/reports/expander-bus.md` (the bus our image drives and what it refuses).
- Stock image: `~/Work/pmr171-re/swd/dump-*/flash_2M.bin` from offset `0x20000`, linked at `0x08020000`, with `tools/stock-ana.sh` (STOCK_ANA_DIR=~/Work/pmr171-ana-2; the folder is yours alone).

## What to change

Worktree `~/Work/pmr171-wt/start-trace`, branch `start-trace` here; the fork is not changed and nothing is built (the coordinator makes the worktree and sets the commit identity).

1. The start state: the settings-reset routine and what it writes to `ts+0x10e` and `ts+0xdc` (mode, filter path, band, frequency), and what a normal power-up restores. Compare with UHSDR's defaults for the same fields.
2. The 0x55-0x64 save: whether a CAT set of a calibration value is saved, by which routine and when (at once, at power-off, never); the callers of `0x08049010`'s store targets in the save routines.
3. MESSAGE: what the main menu's icon switch runs for MESSAGE's index (a screen, a stub, nothing).
4. RADIO: the port H pins of its bus (`0x0806b450`'s calls to `0x0805da34` and `0x0805da88`), whether it is the PH7/PH8 bus our expanders and EEPROM sit on, the chip's address, the step-size setting if any, and how its audio reaches the speaker (a switch bit, the codec, a separate path).
5. 0x44: each of the reply's 26 bytes named against calib-format's channel record (frequency, mode, tones, flags), with confidence.
6. `docs/stock-firmware.md`: each finding in our own words, in the rows and CAT sub-bullets spectrum-trace added.

## Leave alone

No device, no `openocd`, no flashing, no builds. `firmware/`, `pmr171/`, the fork, `docs/hardware-reference.md`, `docs/install.md`. Every TX-side setting: describe, change nothing. Commit nothing from `vendor/` or `swd/`, no stock disassembly or byte dumps, no copied tables, no values from this unit (no channels, calibration or saved settings from the flash backup).

## Checks

- `make -C firmware check test` unchanged.
- Run anything that can loop under `timeout`. Before handing back, list the processes in your worktree and stop yours by pid.
- Small commits, plain one-line messages, no trailers; push each (`git push -u origin start-trace` the first time).
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.
- Running record: write `docs/reports/start-trace.md` at your first commit and keep it current (findings with evidence and confidence, a Next line with the exact next step). Commit it docs-only and push it in the same command as each commit, inside a command you run anyway, never a call of its own. A usage limit can stop you without warning, and the next job carries on from your last push.

## Done when

The checks pass on the final commit. Report at `docs/reports/start-trace.md` (at most 60 lines): commits, each item with confidence, the lines for rx-config, cw-cat and a 0x44 job, what a device run would confirm, Next.

## After

The coordinator merges `start-trace`, adds its lines to the briefs they name, then the next item in `STATUS.md` § Pick up here.
