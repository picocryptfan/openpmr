# rx-panels: the stock's RF, DSP and AF panel values, and what each sets

Agent: pmr171-dev, Opus high. Call budget 50, hard: about 14 for the RF panel, 10 for the DSP panel, 6 for the AF panel's receive items, 6 for the bandwidth defaults and WFM, 6 for the CAT levels, 3 for the doc, the last 5 for the checks and the report. Written 29 Nov 2026 17:38 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force. Roadmap items 14, 15 and 17 (`docs/roadmap.md`), from `docs/reports/rx-dsp.md` § Next.

## Why

rx-dsp found the stock's receive DSP is UHSDR's own: the filters, AGC, NR, NB, notch and FM demodulator are all there, with the stock's panels on top (`docs/reports/rx-dsp.md`). What's missing is what the panels show and set: the steps, ranges and defaults of RFG, IFG, AGC, SQL, AMP, NR, NB and PEAK, the bandwidth each mode starts on, and which UHSDR setting each one writes. With those, a fork job can give our panels and our CAT levels the stock's behaviour on UHSDR's settings (rx-dsp's change list, items 3 and 5; `docs/briefs/cat-stock.md` item 3).

## Read only

- `docs/reports/rx-dsp.md` (all of it, 56 lines); `docs/reports/cat-trace.md`: the command table rows 0D-37 and § Next; `docs/stock-firmware.md`: search "RF ›", "DSP", "AF ›"; read those ranges only.
- Fork, branch `pmr171` (read only, `~/Work/pmr171-open-source/uhsdr/`): the `ts.` fields rx-dsp names (RF gain, codec gain, FM squelch, AGC WDSP fields, NR strength, NB setting, notch), their menu entries for UHSDR's ranges and defaults (open by function).
- Stock image: `~/Work/pmr171-re/swd/dump-*/flash_2M.bin` from offset `0x20000`, linked at `0x08020000`, with `tools/stock-ana.sh` (STOCK_ANA_DIR=~/Work/pmr171-ana). Start at the RF panel builder (`0x08090db6`, from rx-dsp) and its value callbacks; the DSP and AF panels by their strings.

## What to change

Worktree `~/Work/pmr171-wt/rx-panels`, branch `rx-panels` here; the fork is not changed and nothing is built (the coordinator makes the worktree and sets the commit identity).

1. For each panel control (RF: RFG, IFG, AGC, SQL, AMP, and any other item; DSP: NR, NB and PEAK sliders, the PEAK switch; AF: volume, bass, treble and any other receive item): its range, step, default, how it is shown, and the UHSDR field it writes (the `ts.` field, or the stock's own variable if it has no UHSDR equivalent). Evidence and confidence per fact; "unknown" is an answer.
2. The bandwidth key: the path each mode starts on, and the cycle the BW key steps through per mode. Which bands or ranges offer WFM (the MODE long press), if a check limits it.
3. CAT levels: for cat-trace's set commands 0x0D-0x37 that set a level, which panel value or UHSDR field each reaches (the same callback or a store to the same variable). Only as far as the budget goes; the rest in Next.
4. One table: control, stock range, step and default, UHSDR field, UHSDR range and default, and the change our fork needs (a range, a step, a default, a new field).
5. `docs/stock-firmware.md`: the panel values in our own words, closing the gaps they settle (say which).

## Leave alone

No device, no `openocd`, no flashing, no builds. `firmware/`, `pmr171/`, the fork, `docs/hardware-reference.md`, `docs/install.md` (other jobs edit them). TX audio and every TX-side setting (mic gain, compression, power): name them in the table if they share a panel, nothing more. Commit nothing from `vendor/` or `swd/`, no stock disassembly or byte dumps, no values from this unit (defaults from the code are fine; saved settings from the flash backup are not).

## Checks

- `make -C firmware check test` unchanged.
- Small commits, plain one-line messages, no trailers; push each (`git push -u origin rx-panels` the first time).
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.
- Running record: write `docs/reports/rx-panels.md` at your first commit and keep it current (findings with evidence and confidence, the table, a Next line with the exact next step). Commit it docs-only and push it in the same command as each commit, inside a command you run anyway, never a call of its own. A usage limit can stop you without warning, and the next job carries on from your last push.

## Done when

The checks pass on the final commit. Report at `docs/reports/rx-panels.md` (at most 70 lines): commits, the table with confidence, the bandwidth defaults and cycles, the CAT levels reached, the fork's change list (for the next job, whole), Next.

## After

The coordinator merges `rx-panels`, writes the fork job from its list and rx-dsp's, then the next item in `STATUS.md` § Pick up here.
