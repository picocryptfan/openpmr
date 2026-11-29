# settings-trace-2: SPLIT long, the VSWR scan, A-CALL, HAM_AERA and what settings-trace left

Agent: pmr171-dev, Opus high. Call budget 53, hard: about 8 for the FM_SET dialog, 7 for A-CALL, 6 for the VSWR scan, 6 for HAM_AERA and TX-EN, 11 for the other leftovers, 4 for the doc, the last 11 for the checks and the report. Written 29 Nov 2026 18:55 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force. Roadmap items 22, 25, 27, 48 and 50 (`docs/roadmap.md`), gap 3 of `docs/stock-firmware.md`, `docs/reports/settings-trace.md` § Next.

## Why

settings-trace filled the SET menu but ran out of calls before the dialogs and a few items. A fork job needs each one's range, default and what it sends, and the TX-side ones described, before it carries them. This job changes no code.

## Read only

- `docs/reports/settings-trace.md` (all of it, 70 lines: its addresses are your starting points), `docs/stock-firmware.md` § 3, `docs/reports/uart-trace.md` (the ports, for GPS_TRANS), `docs/reports/tx-policy.md` (our band table and region rule, to compare with HAM_AERA), `docs/reports/hamlib-check.md` (search "d11").
- Fork, branch `pmr171` (read only, `git -C ~/Work/pmr171-open-source/uhsdr show pmr171:<path>`): UHSDR's FM tone code (sub tone generation and detection, tone burst), its keyer's message memories, open by function.
- Stock image: `~/Work/pmr171-re/swd/dump-*/flash_2M.bin` from offset `0x20000`, linked at `0x08020000`, with `tools/stock-ana.sh` (STOCK_ANA_DIR as the coordinator names it; the folder is yours alone).

## What to change

Worktree `~/Work/pmr171-wt/settings-trace-2`, branch `settings-trace-2` here; the fork is not changed and nothing is built (the coordinator makes the worktree and sets the commit identity).

1. SPLIT long (the FM_SET dialog): T-CTSS, R-CTSS, L-Voice and L-Time: range, step, default, what each writes (a UHSDR FM tone field or the stock's own), saved where.
2. A-CALL: the KEY1-KEY4 texts (and RTTY's fifth): length, characters allowed, saved where; COUNT and DELAY units; what a send does (UHSDR's keyer, the RTTY encoder, a voice message), and whether it repeats until a key or COUNT ends it.
3. The VSWR scan (BAND, Marker, START): what it does step by step (if it transmits: the power, the step, the dwell, how it stops), the result it shows, saved where. TX-side: describe only.
4. Leftovers: the dimming pattern's tick rate; GPS_TRANS's port and format; CAT 0x0B's byte 11 (the routine at `0x0804ec90`): the VFO, A or B, as Hamlib and PanCAT read it, or on-channel, as ours guesses, with the values each state gives; Factory Reset (what it clears, and whether it touches sector 14, sector 15 or the serial EEPROM: say plainly if it does).
5. TX side, described only: HAM_AERA (the bands each region allows, whether it limits TX only, how it works with OUT-BAND-EN and TX-EN); TX-EN's first-enable date stamp (what sets it, what reads it); VOX (the audio source, threshold units, hang time); the PA power steps (gap 3: the steps between 5 W and 20 W, any per-band limit). Change and recommend nothing beyond naming the UHSDR setting each matches.
6. `docs/stock-firmware.md` § 3: fill the cells for these items and gap 3 if settled, in our own words.

## Leave alone

No device, no `openocd`, no flashing, no builds. `firmware/`, `pmr171/`, the fork, `docs/hardware-reference.md`, `docs/install.md`. Every TX-side setting: describe, change nothing. Commit nothing from `vendor/` or `swd/`, no stock disassembly or byte dumps, no copied tables or strings beyond menu names and option labels, no values from this unit (no callsign, saved texts, tones or settings from the flash backup; defaults from the code are fine).

## Checks

- `make -C firmware check test` unchanged.
- Run anything that can loop under `timeout`. Before handing back, list the processes in your worktree and stop yours by pid.
- Small commits, plain one-line messages, no trailers; push each (`git push -u origin settings-trace-2` the first time).
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.
- Running record: write `docs/reports/settings-trace-2.md` at your first commit and keep it current (findings with evidence and confidence, a Next line with the exact next step). Commit it docs-only and push it in the same command as each commit, inside a command you run anyway, never a call of its own. A usage limit can stop you without warning, and the next job carries on from your last push.

## Done when

The checks pass on the final commit. Report at `docs/reports/settings-trace-2.md` (at most 60 lines): commits, each item with confidence, the TX-side items as found, the fork's change list for these items (whole), what a device run would confirm, Next.

## After

The coordinator merges `settings-trace-2`, adds its change list to the fork job it names, then the next item in `STATUS.md` § Pick up here.
