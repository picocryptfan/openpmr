# bw-cat-trace: the BW key, the WFM band check and the CAT commands still unread

Agent: pmr171-dev, Opus high. Call budget 50, hard: about 12 for the BW key, 5 for the WFM check, 10 for CAT 0x28-0x37, 12 for 0x2E, 0x39, 0x44, 0x55-0x64 and 0x04's reply, 4 for the doc, the last 7 for the checks and the report. Written 29 Nov 2026 17:57 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force. Roadmap items 14, 15 and 17 (`docs/roadmap.md`), from `docs/reports/rx-panels.md` § Next and `docs/reports/cat-fix.md` § Next.

## Why

The next fork job (`rx-config`) gives our panels, BW key and CAT levels the stock's behaviour on UHSDR's settings. rx-panels read the panel ranges but not the bandwidth each mode starts on, the cycle the BW key steps through, or whether WFM is offered only on some bands; and nobody has read CAT 0x28-0x37, the 0x2E parameter block, 0x39 (spectrum), 0x44, 0x55-0x64 or what 0x04 replies. This job reads them so `rx-config` and the PC software path have every layout. It changes no code.

## Read only

- `docs/reports/rx-panels.md` (all, 60 lines), `docs/reports/rx-dsp.md` § Stock beside UHSDR, `docs/reports/cat-trace.md` (the command table and § Next), `docs/reports/cat-fix.md` (all, 40 lines).
- `firmware/cat/cat_dispatch.c` and `cat_dispatch.h` (what ours does with each command now; open by function).
- Fork, branch `pmr171`, read only (`~/Work/pmr171-open-source/uhsdr/`): UHSDR's filter path table and per-mode filter memory (`FilterPathInfo`, `filter_path_mem`; open by function), `FLAGS2_FM_MODE_DEVIATION_5KHZ`.
- Stock image: `~/Work/pmr171-re/swd/dump-*/flash_2M.bin` from offset `0x20000`, linked at `0x08020000`, with `tools/stock-ana.sh` (STOCK_ANA_DIR given in your prompt). Start from the writers of the per-mode filter path memory (rx-dsp names the table) and the MODE long-press handler; the CAT handlers at the addresses `docs/reports/cat-fix.md` § Next gives, and the command table at `0x08057b34`.

## What to change

Worktree `~/Work/pmr171-wt/bw-cat-trace`, branch `bw-cat-trace` here; the fork is not changed and nothing is built (the coordinator makes the worktree and sets the commit identity).

1. The BW key: per mode (LSB, USB, CW, AM, FM/NFM, WFM, digital), the filter path it starts on after a reset, the paths the key steps through and in what order, and whether the choice is kept per mode or per band. As UHSDR path names or bandwidths, with evidence and confidence per fact ("unknown" is an answer).
2. WFM: whether the MODE long press is limited by band or frequency, and what it does where it isn't offered.
3. CAT 0x28-0x37: for each, what it sets or reports, its data layout and its reply, and the UHSDR field or stock variable it reaches (as rx-panels did for 0x0D-0x20).
4. CAT 0x2E (the parameter block: its fields in order), 0x39 (spectrum: points, scale, rate, how it is requested), 0x44, 0x55-0x64 and 0x04's reply: layout and meaning, compared with `firmware/cat` (match, mismatch, missing in ours). The d17 rounding cat-fix left open: truncate or round, and a recommendation.
5. One list for `rx-config` and one for a later `firmware/cat` job: each change as one line (what, which field, which test would show it).
6. `docs/stock-firmware.md`: the BW defaults and cycle, the WFM rule and the CAT rows, in our own words.

## Leave alone

No device, no `openocd`, no flashing, no builds. `firmware/`, `pmr171/`, the fork, `docs/hardware-reference.md`, `docs/install.md`. Every TX-side command and setting (power, mic, PTT, TX limits): describe it, change nothing. Commit nothing from `vendor/` or `swd/`, no stock disassembly or byte dumps, no copied tables, no values from this unit (defaults from the code are fine; saved settings from the flash backup are not).

## Checks

- `make -C firmware check test` unchanged.
- Run anything that can loop under `timeout`. Before handing back, list the processes in your worktree and stop yours by pid.
- Small commits, plain one-line messages, no trailers; push each (`git push -u origin bw-cat-trace` the first time).
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.
- Running record: write `docs/reports/bw-cat-trace.md` at your first commit and keep it current (findings with evidence and confidence, a Next line with the exact next step). Commit it docs-only and push it in the same command as each commit, inside a command you run anyway, never a call of its own. A usage limit can stop you without warning, and the next job carries on from your last push.

## Done when

The checks pass on the final commit. Report at `docs/reports/bw-cat-trace.md` (at most 70 lines): commits, the BW table per mode, the WFM rule, the CAT rows with confidence, item 5's two lists (whole), what a device run would confirm, Next.

## After

The coordinator merges `bw-cat-trace` and adds its `rx-config` list to `docs/briefs/rx-config.md`, then the next item in `STATUS.md` § Pick up here.
