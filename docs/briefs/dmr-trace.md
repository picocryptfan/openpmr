# dmr-trace: the DMR module's bus, the hop sync, the FHSS key fields and the RADIO app's tuner

Agent: pmr171-dev, Opus high. Call budget 50, hard: about 16 for DMR's bus and chip, 8 for the hop sync, 6 for the FHSS key fields, 8 for RADIO, 3 for MESSAGE, 3 for the doc, the last 6 for the checks and the report. Written 29 Nov 2026 18:02 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force. Roadmap items 41, 42, 43, 44 and 71 (`docs/roadmap.md`), from `docs/reports/apps-trace.md` § Next.

## Why

apps-trace found the stock carries a whole DMR and dPMR stack, started only when PI9 reads high at boot, but not how the stack reaches the module: none of the five serial ports carries it, and the stack's own code loads no peripheral address. It found the FHSS hop step (the memory channels in order, up to 1000 hops per second) but not what sets its sync flag, and the Encryption, Secret Key and ID fields stored with nothing found reading them. It also found a RADIO app for broadcast FM that rx-dsp's WFM (UHSDR's 5 kHz FM) can't be. Our firmware has to drive whatever hardware these use, so each needs naming before it is planned. This job changes no code.

## Read only

- `docs/reports/apps-trace.md` (all, 60 lines); `docs/reports/board-chips.md` (the chips and buses found; the SPI2 devices and their selects), `docs/reports/uart-trace.md` § Port table, `docs/pin-map.md` rows PI9, PB5 and PD6 (search them).
- Stock image: `~/Work/pmr171-re/swd/dump-*/flash_2M.bin` from offset `0x20000`, linked at `0x08020000`, with `tools/stock-ana.sh` (STOCK_ANA_DIR given in your prompt). Start from the addresses apps-trace § Next and § DMR give.

## What to change

Worktree `~/Work/pmr171-wt/dmr-trace`, branch `dmr-trace` here; the fork is not changed and nothing is built (the coordinator makes the worktree and sets the commit identity). Evidence and confidence per fact; "unknown" is an answer.

1. DMR: follow the stack's lowest calls down to the HAL or a register write, and name its bus (SPI, I2C, SAI, a UART not yet found, a parallel bus), the pins and select, the clock and mode, and the chip if its register use or strings name it (a known DMR baseband: HR_C5000/HR_C6000, AT1846S beside it, or another). What happens to the audio and RF path when DMR is on (the BK4819, the codec, the expanders).
2. FHSS sync: who calls the function that zeroes the hop index and sets the sync flag (the PB5 interrupt, a GPS sentence, a timer, a key), how often, and what sets the GPS-ready flag. The hop rate path above 15 hops per second that apps-trace left. In our own words; no tables or constants copied.
3. FHSS key fields: every reader of the Encryption, Secret Key, OWN ID and Target ID fields, anywhere in the image (the DMR stack, the audio path, CAT, the hop step). If none, say so with how the search was done.
4. RADIO: what it tunes with (a broadcast FM chip on a bus: name it by its register use, or the main receive chain at a wider rate), its range and step, its volume path, and its stations or presets if any.
5. MESSAGE: what the icon opens, as far as 3 calls go.
6. `docs/stock-firmware.md`: the findings in our own words, in the DMR, FHSS and app rows apps-trace wrote; `docs/reports/dmr-trace.md`: the evidence.

## Leave alone

No device, no `openocd`, no flashing, no builds. `firmware/`, `pmr171/`, the fork, `docs/hardware-reference.md` (the coordinator moves the hardware facts there after the merge), `docs/install.md`. Every TX-side setting: describe it, change nothing. Commit nothing from `vendor/` or `swd/`, no stock disassembly or byte dumps, no copied tables, keys or seeds, no values from this unit (no IDs, keys or saved settings from the flash backup).

## Checks

- `make -C firmware check test` unchanged.
- Run anything that can loop under `timeout`. Before handing back, list the processes in your worktree and stop yours by pid.
- Small commits, plain one-line messages, no trailers; push each (`git push -u origin dmr-trace` the first time).
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.
- Running record: write `docs/reports/dmr-trace.md` at your first commit and keep it current (findings with evidence and confidence, a Next line with the exact next step). Commit it docs-only and push it in the same command as each commit, inside a command you run anyway, never a call of its own. A usage limit can stop you without warning, and the next job carries on from your last push.

## Done when

The checks pass on the final commit. Report at `docs/reports/dmr-trace.md` (at most 70 lines): commits, DMR's bus, pins and chip with confidence, the hop sync, the key fields' readers, RADIO's tuner, MESSAGE, the hardware facts for `docs/hardware-reference.md` (a list the coordinator can take whole), what a device run or a board photo would confirm, Next.

## After

The coordinator merges `dmr-trace`, moves its hardware facts to `docs/hardware-reference.md`, updates roadmap items 41-44 and 71, then the next item in `STATUS.md` § Pick up here.
