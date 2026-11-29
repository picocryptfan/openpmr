# settings-trace-4: the band lists, OUT-BAND-EN and TX-EN, VOX, and what settings-trace-3 left

Agent: pmr171-dev, Opus high. Call budget 40, hard: about 9 for the band lists and their readers, 7 for VOX, 5 for TX-EN's date stamp, 5 for the scan's power and the range flag, 4 for the dimming tick and GPS_TRANS, 2 for the doc, the last 8 for the checks and the report. Items are in priority order: if calls run short, the last ones go undone. Written 29 Nov 2026 19:20 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force. Roadmap items 20, 22, 25 and 48 (`docs/roadmap.md`), `docs/reports/settings-trace-3.md` § Next.

## Why

Our TX lock and region lock are settings, off by default, and the release carries every stock setting. To offer the stock's region choice as that setting, a fork job needs HAM_AERA's band lists and how OUT-BAND-EN and TX-EN gate TX; VOX is a stock feature to carry. settings-trace-3 found where these live but ran out of room for them. This job changes no code.

## Read only

- `docs/reports/settings-trace-3.md` (all of it, 46 lines: its addresses are your starting points), `docs/reports/settings-trace-2.md` § Next, `docs/reports/tx-policy.md` (our band table and region rule, to compare with), `docs/reports/uart-trace.md` (the ports, for GPS_TRANS).
- Stock image: `~/Work/pmr171-re/swd/dump-*/flash_2M.bin` from offset `0x20000`, linked at `0x08020000`, with `tools/stock-ana.sh` (STOCK_ANA_DIR=~/Work/pmr171-ana; the folder is yours alone). Its header lists the call-graph queries: `reach` (a call closure and its flash, I2C and soft-I2C users), `path` (the shortest call path) and `listing` (a linear disassembly, written under STOCK_ANA_DIR only). Use them; don't write your own.

## What to change

Worktree `~/Work/pmr171-wt/settings-trace-4`, branch `settings-trace-4` here; the fork is not changed and nothing is built (the coordinator makes the worktree and sets the commit identity).

1. HAM_AERA's band lists: the RAM init of `0x240003e8`-`0x24000550` (a copy from a table in flash, or code), each region's bands as edges in kHz in our own table form, and the readers: where TX checks the list, OUT-BAND-EN and TX-EN, in which order, and what each refusal shows.
2. VOX: the audio source it listens to, the threshold's units and range, the hang time, what keys TX and what drops it, saved where. Name the UHSDR setting each matches.
3. TX-EN's first-enable date stamp: what sets it, from which clock, what reads it, saved where.
4. The VSWR scan's drive power, and what sets the range flag `ts+0x128`.
5. The dimming pattern's tick rate (the timer or loop that steps it); GPS_TRANS's port and format (`0x0803a768`).
6. `docs/stock-firmware.md` § 3: fill the cells these settle, in our own words.

TX side throughout: describe only. Change and recommend nothing beyond naming the UHSDR setting each matches.

## Leave alone

No device, no `openocd`, no flashing, no builds. `firmware/`, `pmr171/`, the fork, `docs/hardware-reference.md`, `docs/install.md`. Commit nothing from `vendor/` or `swd/`, no stock disassembly or byte dumps, no copied tables beyond band edges restated as our own list, no values from this unit (no saved settings, dates or texts from the flash backup; defaults from the code are fine).

## Checks

- `make -C firmware check test` unchanged.
- Run anything that can loop under `timeout`. Before handing back, list the processes in your worktree and stop yours by pid.
- Small commits, plain one-line messages, no trailers; push each (`git push -u origin settings-trace-4` the first time).
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.
- Running record: write `docs/reports/settings-trace-4.md` at your first commit and keep it current (findings with evidence and confidence, a Next line with the exact next step). Commit it docs-only and push it in the same command as each commit, inside a command you run anyway, never a call of its own. A usage limit can stop you without warning, and the next job carries on from your last push.

## Done when

The checks pass on the final commit. Report at `docs/reports/settings-trace-4.md` (at most 50 lines): commits, each item with confidence, the TX-side items as found, the fork's change list for these items, what a device run would confirm, Next.

## After

The coordinator merges `settings-trace-4`, adds its change list to the fork job it names, then the next item in `STATUS.md` § Pick up here.
