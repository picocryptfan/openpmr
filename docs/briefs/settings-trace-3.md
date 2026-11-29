# settings-trace-3: Factory Reset, HAM_AERA's TX side, the VSWR scan, the PA steps and CAT 0x0B's byte 11

Agent: pmr171-dev, Opus high. Call budget 48, hard: about 8 for Factory Reset, 7 for HAM_AERA, 7 for the VSWR scan, 7 for the PA steps, 6 for 0x0B's byte 11, 3 for the doc, the last 10 for the checks and the report. Items are in priority order: if calls run short, the last ones go undone. Written 29 Nov 2026 19:08 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force. Roadmap items 20, 22, 25 and 48 (`docs/roadmap.md`), gap 3 of `docs/stock-firmware.md`, `docs/reports/settings-trace-2.md` § Next.

## Why

settings-trace-2 ran out of calls before these. Factory Reset decides whether a stock reset can touch the calibration (sectors 14 and 15, the serial EEPROM); the TX-side items must be described before a fork job decides how ours carries them; 0x0B's byte 11 decides whether Hamlib can switch the VFO back to A. This job changes no code.

## Read only

- `docs/reports/settings-trace-2.md` and `docs/reports/settings-trace.md` (their addresses are your starting points), `docs/stock-firmware.md` § 3 and gap 3, `docs/reports/tx-policy.md` (our band table and region rule), `docs/reports/hamlib-check.md` (search "d11"), `docs/reports/cat-trace.md` (0x0B's layout).
- Fork, branch `pmr171` (read only, `git -C ~/Work/pmr171-open-source/uhsdr show pmr171:<path>`): UHSDR's power levels and band limits, open by function.
- Stock image: `~/Work/pmr171-re/swd/dump-*/flash_2M.bin` from offset `0x20000`, linked at `0x08020000`, with `tools/stock-ana.sh` (STOCK_ANA_DIR as the coordinator names it; the folder is yours alone).

## What to change

Worktree `~/Work/pmr171-wt/settings-trace-3`, branch `settings-trace-3` here; the fork is not changed and nothing is built (the coordinator makes the worktree and sets the commit identity).

1. Factory Reset (`0x080499a0`): what it clears and resets, step by step, and whether it erases or writes flash sector 14, sector 15 or the serial EEPROM. Say plainly if it does, with the evidence.
2. HAM_AERA, described only: the five band tables (where they are built, the bands each allows), and whether the setting limits TX (the readers of `ts+0x5bd` at `0x08043ade` and `0x08045ae4`), receive, or only the display; how it works with OUT-BAND-EN (id 298) and TX-EN (id 169).
3. The VSWR scan, described only: whether it transmits, and if so the power, the step, the dwell per step and how it stops (a key, the band's end, a high SWR); what it shows and saves.
4. The PA power steps (gap 3), described only: the steps between 5 W and 20 W, how a step becomes a drive level, and any per-band limit.
5. CAT 0x0B's byte 11 (`0x0804ec90`): the VFO, A or B, as Hamlib and PanCAT read it, or on-channel, as ours guesses, with the value each state gives.
6. `docs/stock-firmware.md` § 3 and gap 3: fill the cells for these items, in our own words.

## Leave alone

No device, no `openocd`, no flashing, no builds. `firmware/`, `pmr171/`, the fork, `docs/hardware-reference.md`, `docs/install.md`. Every TX-side setting: describe, change and recommend nothing beyond naming the UHSDR setting each matches. Commit nothing from `vendor/` or `swd/`, no stock disassembly or byte dumps, no copied tables or strings beyond menu names and option labels, no values from this unit (defaults from the code are fine).

## Checks

- `make -C firmware check test` unchanged.
- Run anything that can loop under `timeout`. Before handing back, list the processes in your worktree and stop yours by pid.
- Small commits, plain one-line messages, no trailers; push each (`git push -u origin settings-trace-3` the first time).
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.
- Running record: write `docs/reports/settings-trace-3.md` at your first commit and keep it current (findings with evidence and confidence, a Next line with the exact next step). Commit it docs-only and push it in the same command as each commit, inside a command you run anyway, never a call of its own. A usage limit can stop you without warning, and the next job carries on from your last push.

## Done when

The checks pass on the final commit. Report at `docs/reports/settings-trace-3.md` (at most 50 lines): commits, each item with confidence, the TX-side items as found, what a device run would confirm, Next (including what's still left of settings-trace-2's list: TX-EN's date stamp, VOX, the dimming tick rate, GPS_TRANS's port).

## After

The coordinator merges `settings-trace-3`, adds what the fork needs to the job it names, then the next item in `STATUS.md` § Pick up here.
