# spectrum-trace: the WFM check, CAT 0x39, 0x44 and 0x04, and the power and calibration commands' details

Agent: pmr171-dev, Opus high. Call budget 50, hard: about 6 for the WFM check, 4 for the start path, 10 for 0x39, 4 each for 0x44 and 0x04, 5 for 0x2C and the 0x55-0x64 save, 8 for RADIO, 2 for MESSAGE, 2 for the doc, the last 5 for the checks and the report. Written 29 Nov 2026 18:10 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force. Roadmap items 15, 17, 19, 41, 44 and 51 (`docs/roadmap.md`), from `docs/reports/bw-cat-trace.md` § Next and § 5b.

## Why

bw-cat-trace ran out of budget before the MODE long press (is WFM limited by band?), CAT 0x39 (the spectrum the stock PC software draws), 0x44 and what 0x04 replies; and its § 5b list for the next CAT job needs two facts checked first: what 0x2C compares against (`0x08056c1c`), and whether the per-band calibration values 0x55-0x64 set are ever saved. With these, `rx-config` and the later `cw-cat` job have every layout. This job changes no code.

## Read only

- `docs/reports/bw-cat-trace.md` (all, 61 lines), `docs/reports/dmr-trace.md` § RADIO and § Next, `docs/reports/cat-trace.md` (the command table rows 0x04, 0x39, 0x44), `firmware/cat/cat_dispatch.h` (`spectrum_enable`, the 0x39 handling) and `cat_proto.h` (`cat_parser_set_spectrum_len`).
- Fork, branch `pmr171`, read only: UHSDR's spectrum and waterfall buffer (the FFT size and scale it keeps; open by function).
- Stock image: `~/Work/pmr171-re/swd/dump-*/flash_2M.bin` from offset `0x20000`, linked at `0x08020000`, with `tools/stock-ana.sh` (STOCK_ANA_DIR given in your prompt). Start from the addresses bw-cat-trace § Next gives.

## What to change

Worktree `~/Work/pmr171-wt/spectrum-trace`, branch `spectrum-trace` here; the fork is not changed and nothing is built (the coordinator makes the worktree and sets the commit identity). Evidence and confidence per fact; "unknown" is an answer.

1. WFM: the MODE long-press handler: any band or frequency test before the deviation flag toggles, and what it does where WFM isn't offered.
2. The filter path each mode starts on after a settings reset (UHSDR's defaults or the stock's own).
3. CAT 0x39: how the PC asks for the spectrum (on, off, a rate), what each frame carries (points, span, scale and offset, which buffer it is read from), how often frames go out and on which port, compared with ours.
4. CAT 0x44 and 0x04's reply: layout and meaning, compared with ours.
5. CAT 0x2C: what `0x08056c1c` holds and what 0x2C changes when d0 matches it. CAT 0x55-0x64: whether a later save (a settings save, power-off, a menu exit) writes the values they set to flash or the serial EEPROM, and where.
6. RADIO (dmr-trace § Next): from its dialog's callback (the frame before the "93.8" widget, near `0x080ED4A0`), what tunes it (a broadcast FM chip on a bus, named by its register use, or the main receive chain), its range, step and volume path. MESSAGE: what the main menu's icon switch does for it, in 2 calls.
7. `docs/stock-firmware.md`: the findings in our own words, beside bw-cat-trace's and dmr-trace's rows.

## Leave alone

No device, no `openocd`, no flashing, no builds. `firmware/`, `pmr171/`, the fork, `docs/hardware-reference.md`, `docs/install.md`. Every TX-side command (0x28, 0x2C, 0x56): describe it, change nothing. Commit nothing from `vendor/` or `swd/`, no stock disassembly or byte dumps, no copied tables, no values from this unit.

## Checks

- `make -C firmware check test` unchanged.
- Run anything that can loop under `timeout`. Before handing back, list the processes in your worktree and stop yours by pid.
- Small commits, plain one-line messages, no trailers; push each (`git push -u origin spectrum-trace` the first time).
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.
- Running record: write `docs/reports/spectrum-trace.md` at your first commit and keep it current (findings with evidence and confidence, a Next line with the exact next step). Commit it docs-only and push it in the same command as each commit, inside a command you run anyway, never a call of its own. A usage limit can stop you without warning, and the next job carries on from your last push.

## Done when

The checks pass on the final commit. Report at `docs/reports/spectrum-trace.md` (at most 60 lines): commits, each item with confidence, the changes `rx-config`, `cw-cat` and a spectrum job need (one line each), what a device run would confirm, Next.

## After

The coordinator merges `spectrum-trace`, adds its lines to the `rx-config` and `cw-cat` briefs, then the next item in `STATUS.md` § Pick up here.
