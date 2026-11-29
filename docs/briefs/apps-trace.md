# apps-trace: what each stock app does and what it drives

Agent: pmr171-dev, Opus high. Call budget 55, hard: about 10 for DMR, 8 each for HFSS with the key setting, Q-CHAT with MESSAGE, and APRS with LoRa, 6 for ALE and Doppler, 5 for scanning, 4 for the doc, the last 6 for the checks and the report. Written 29 Nov 2026 17:48 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force. Roadmap items 36-44 (`docs/roadmap.md`), gaps 4 and 5 of `docs/stock-firmware.md`.

## Why

Release 0.5 keeps and improves every stock app, but the manual lists several without saying what they do (gap 5: Doppler tracking, ALE, LoRa, Q-CHAT, APRS, MESSAGE), and says nothing about scanning (gap 4). DMR needs a module the board may or may not carry, on a bus nobody has traced. Before any of these is planned, we need to know what each one is in the image: a working feature, a stub, or a menu entry with nothing behind it. This job changes no code.

## Read only

- `docs/stock-firmware.md`: the application list (search "application list"), the HFSS and DMR rows (search "HFSS ›", "DMR ›"), § Gaps; `docs/reports/board-chips.md` (the chips and buses found), `docs/reports/uart-trace.md` § Port table (which serial port carries what; the cellular module's APRS-IS reports).
- Stock image: `~/Work/pmr171-re/swd/dump-*/flash_2M.bin` from offset `0x20000`, linked at `0x08020000`, with `tools/stock-ana.sh` (STOCK_ANA_DIR=~/Work/pmr171-ana). Start from each app's menu string and its screen's draw and key handlers.

## What to change

Worktree `~/Work/pmr171-wt/apps-trace`, branch `apps-trace` here; the fork is not changed and nothing is built (the coordinator makes the worktree and sets the commit identity).

1. For each app, with evidence and confidence per fact ("unknown" is an answer): DMR, A-CALL, Q-CHAT, HFSS, MESSAGE, APRS, LoRa, ALE, Doppler tracking, and any app in the image the manual doesn't list. What it is (working, stub, menu entry only), what it sends and receives on air (mode, rate, framing, if found), the hardware it drives (chip, bus, pins, serial port), its settings with ranges and defaults, and how it uses GPS time if it does.
2. DMR: how the image finds the module (a probe, a fixed setting), its bus and chip (a known DMR baseband by its register use or strings), and what the radio does when it is absent.
3. HFSS and the key setting: the hop rate, how the hop pattern is made (a table, a generator, its seed and inputs), how GPS time syncs it, and what the key or encryption setting changes, if anything. Describe the method in our own words; no tables or constants copied.
4. Scanning: whether the stock has memory, band or range scan, and its settings.
5. `docs/stock-firmware.md`: each app in our own words, closing gaps 4 and 5 as far as the trace settles them (say which parts).

## Leave alone

No device, no `openocd`, no flashing, no builds. `firmware/`, `pmr171/`, the fork, `docs/hardware-reference.md`, `docs/install.md`. Every TX-side setting: describe, change nothing. Commit nothing from `vendor/` or `swd/`, no stock disassembly or byte dumps, no copied tables, keys or seeds, no values from this unit (no IDs, keys or saved settings from the flash backup).

## Checks

- `make -C firmware check test` unchanged.
- Run anything that can loop under `timeout`. Before handing back, list the processes in your worktree and stop yours by pid.
- Small commits, plain one-line messages, no trailers; push each (`git push -u origin apps-trace` the first time).
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.
- Running record: write `docs/reports/apps-trace.md` at your first commit and keep it current (findings with evidence and confidence, a Next line with the exact next step). Commit it docs-only and push it in the same command as each commit, inside a command you run anyway, never a call of its own. A usage limit can stop you without warning, and the next job carries on from your last push.

## Done when

The checks pass on the final commit. Report at `docs/reports/apps-trace.md` (at most 70 lines): commits, one row per app (what it is, hardware, confidence), DMR, HFSS, scanning, what each app needs from our firmware (a short list per app for the roadmap), what a device run would confirm, Next.

## After

The coordinator merges `apps-trace`, updates `docs/roadmap.md` items 36-44 from it, then the next item in `STATUS.md` § Pick up here.
