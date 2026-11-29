# rx-dsp: the stock's receive DSP settings and WFM, traced and set against UHSDR's

Agent: pmr171-dev, Opus high. Call budget 50, hard: about 10 for the bandwidths, 8 for AGC, 10 for the noise tools, 12 for WFM, 4 for the doc, the last 6 for the checks and the report. Written 29 Nov 2026 17:22 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force. Roadmap items 14, 15 and 19 (`docs/roadmap.md`), release 0.2.

## Why

Release 0.2 needs every stock bandwidth (to 4.8 kHz) and UHSDR's wider set, AGC, the noise tools at least as good as the stock's, and every stock receive mode, WFM included. UHSDR has most of the DSP already, but nobody has set the stock's choices beside it: its bandwidth list per mode, its AGC steps, NR, NB and notch ranges, and how it demodulates WFM (UHSDR has narrow FM only, at a 48 kHz audio rate, and the stock never tunes the BK4819 in receive, `docs/reports/bk4819.md`). The manual leaves several units and steps out (`docs/stock-firmware.md` gaps). This job finds the facts and the list of changes; it changes no code.

## Read only

- `docs/stock-firmware.md`: search "BW", "AGC", "NR", "NB", "notch", "WFM", "RF ›"; read those ranges only. `docs/reports/audio-sai.md` § Findings (the SAI rates), `docs/reports/spi4-pll.md` (the LO and IF).
- Fork, branch `pmr171`: UHSDR's filter table (`grep -rln FilterInfo drivers/audio`), AGC (`agc_wdsp`), NR, NB and notch settings, the FM demodulator and its sample rate; open by function.
- Stock image: `~/Work/pmr171-re/swd/dump-*/flash_2M.bin` from offset `0x20000`, linked at `0x08020000` (not `FW-NEW.bin`, which differs), with `tools/stock-ana.sh` (STOCK_ANA_DIR=~/Work/pmr171-ana). Start from the menu strings (`str BW`, `str AGC`, `str WFM`) and follow the values to where they are used.

## What to change

Worktree `~/Work/pmr171-wt/rx-dsp`, branch `rx-dsp` here; the fork is not changed and nothing is built (the coordinator makes the worktree and sets the commit identity).

1. From the stock image, with evidence and confidence per fact ("unknown" is an answer): the bandwidth list for each mode and its default; the AGC steps and what each sets (attack, decay, hang, if found); NR, NB, notch and peak, their ranges and defaults; the RF and IF gain ranges; squelch.
2. WFM: the IQ or audio sample rate it runs at, the decimation, the demodulator and de-emphasis, stereo or not, the bandwidth, and which ranges it is offered on; whether it needs a different SAI or LO set-up from the other modes.
3. A table of each fact beside UHSDR's equivalent, and the list of changes the fork needs, each marked config (a table or default) or code (a new demodulator, a new rate), for the next job to take whole.
4. `docs/stock-firmware.md`: the facts in our own words, closing the gaps they settle (say which).

## Leave alone

No device, no `openocd`, no flashing, no builds. `firmware/`, `pmr171/`, the fork, `docs/hardware-reference.md` (another job is editing it). TX audio and every TX-side setting. Commit nothing from `vendor/` or `swd/`, no stock disassembly or byte dumps, no values from this unit.

## Checks

- `make -C firmware check test` unchanged.
- Small commits, plain one-line messages, no trailers; push each (`git push -u origin rx-dsp` the first time).
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.
- Running record: write `docs/reports/rx-dsp.md` at your first commit and keep it current (findings with evidence and confidence, the table, a Next line with the exact next step). Commit it docs-only and push it in the same command as each commit, inside a command you run anyway, never a call of its own. A usage limit can stop you without warning, and the next job carries on from your last push.

## Done when

The checks pass on the final commit. Report at `docs/reports/rx-dsp.md` (at most 70 lines): commits, the stock's settings with confidence, WFM, the table beside UHSDR's, the changes as a list, Next.

## After

The coordinator merges `rx-dsp`, then the next item in `STATUS.md` § Pick up here.
