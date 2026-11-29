# radio-trace: the app list's selection, MESSAGE's target, and how the stock drives the RADIO chip and its audio

Agent: pmr171-dev, Opus high. Call budget 35, hard: about 8 for the app list's switch, 8 for RADIO's audio path, 9 for the chip's commands, 3 for the doc, the last 7 for the checks and the report. Written 29 Nov 2026 18:45 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force. Roadmap items 41 and 44 (`docs/roadmap.md`), `docs/reports/start-trace.md` § Next.

## Why

Our broadcast FM app (roadmap 41) needs to know how the stock tunes the RDA5807-family chip and how its audio reaches the speaker, and the app list's last untraced icon (MESSAGE) decides whether item 44 has anything to carry. start-trace found the chip's bus and address and MESSAGE's index but not the selection switch or the audio path. This job changes no code.

## Read only

- `docs/reports/start-trace.md` (all of it, 44 lines: § 3 and § 4 are your starting points), `docs/reports/spectrum-trace.md` (search "RADIO", "0x04"), `docs/reports/apps-trace.md` (the app list), `docs/reports/expander-bus.md` and `docs/reports/audio-sai.md` (the expander bits and the codec path we know).
- `docs/stock-firmware.md` rows RADIO and MESSAGE (§ 3) and gap 5.
- Stock image: `~/Work/pmr171-re/swd/dump-*/flash_2M.bin` from offset `0x20000`, linked at `0x08020000`, with `tools/stock-ana.sh` (STOCK_ANA_DIR=~/Work/pmr171-ana-2; the folder is yours alone). Start at the app list builder `0x08091604` and its dialog callback, and RADIO's routines `0x0806b450`, `0x0806b0f0` and `0x0806b094`.

## What to change

Worktree `~/Work/pmr171-wt/radio-trace`, branch `radio-trace` here; the fork is not changed and nothing is built (the coordinator makes the worktree and sets the commit identity).

1. The app list: the routine that runs when an icon is chosen, and for each of the 12 indexes what it opens (a screen, a stub, nothing). MESSAGE (index 5) first; "unknown" is an answer.
2. RADIO's audio: what changes when RADIO opens and closes (an expander bit, a codec input or gain, an analog switch, the SAI stream muted), and how the main receiver's audio is restored. Evidence and confidence per step.
3. RADIO's chip: each command the stock sends (power up, tune, volume, mute, seek or scan if any, band and channel spacing), the registers it writes and reads in words (the chip's datasheet is public; no byte dumps), the frequency range and step, whether it reads stereo, signal strength or RDS, and what it saves (volume, last frequency, presets) and where.
4. `docs/stock-firmware.md`: the RADIO and MESSAGE rows and gap 5, in our own words. Hardware facts (pins, expander bits, the codec input) go in a "Hardware facts for docs/hardware-reference.md" section of your report, not in that file.

## Leave alone

No device, no `openocd`, no flashing, no builds. `firmware/`, `pmr171/`, the fork, `docs/hardware-reference.md`, `docs/install.md`. Every TX-side setting: describe, change nothing. Commit nothing from `vendor/` or `swd/`, no stock disassembly or byte dumps, no copied tables, no values from this unit (no saved stations or settings from the flash backup).

## Checks

- `make -C firmware check test` unchanged.
- Run anything that can loop under `timeout`. Before handing back, list the processes in your worktree and stop yours by pid.
- Small commits, plain one-line messages, no trailers; push each (`git push -u origin radio-trace` the first time).
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.
- Running record: write `docs/reports/radio-trace.md` at your first commit and keep it current (findings with evidence and confidence, a Next line with the exact next step). Commit it docs-only and push it in the same command as each commit, inside a command you run anyway, never a call of its own. A usage limit can stop you without warning, and the next job carries on from your last push.

## Done when

The checks pass on the final commit. Report at `docs/reports/radio-trace.md` (at most 50 lines): commits, each item with confidence, the hardware facts, the lines for a broadcast FM job (the chip driver's commands, the audio switch, what to save), what a device run would confirm, Next.

## After

The coordinator merges `radio-trace`, moves its hardware facts into `docs/hardware-reference.md`, writes the broadcast FM job from its lines, then the next item in `STATUS.md` § Pick up here.
