# usb-trace: the stock's USB-C device, traced and set against UHSDR's

Agent: pmr171-dev, Opus high. Call budget 50, hard: about 8 for the core and its pins, 12 for the descriptors, 12 for the audio formats and data path, 8 for the comparison with UHSDR, 4 for the doc, the last 6 for the checks and the report. Written 29 Nov 2026 17:12 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force. Roadmap items 17 and 18 (`docs/roadmap.md`).

## Why

The goal says the stock PC software works unchanged over USB-C. `docs/hardware-reference.md` says USB-C is a CDC-ACM serial and USB Audio composite device, but nobody has traced it: which OTG core and pins, the ids the PC software looks for, the interfaces and endpoints, the audio formats and rates. UHSDR has its own composite CDC and audio device (`drivers/usb/`), so if the stock's core, pins and classes match, most of the work is ids and formats; if they differ, we need to know before the CAT fix job.

## Read only

- `docs/hardware-reference.md`: search "USB"; `docs/pin-map.md`: search "PA11", "PA12", "OTG", "ULPI"; `docs/stock-firmware.md`: search "USB".
- Fork, branch `pmr171`: `drivers/usb/` (open by function: the descriptors, `usb_device.c`, `usbd_cdc_if.c`, the audio class), and where `PMR171_BOARD` builds turn USB on or off.
- Stock image: `~/Work/pmr171-re/swd/dump-*/flash_2M.bin` from offset `0x20000`, linked at `0x08020000`. Trace it with `tools/stock-ana.sh` (STOCK_ANA_DIR=~/Work/pmr171-ana; its header says how). Start from the USB core's register base and the descriptor tables (string descriptors are UTF-16).

## What to change

Worktree `~/Work/pmr171-wt/usb-trace`, branch `usb-trace` here; the fork is not changed and nothing is built (the coordinator makes the worktree and sets the commit identity).

1. From the stock image, with evidence and confidence per fact ("unknown" is an answer): which OTG core (FS or HS, internal PHY or ULPI) and its pins; the device's vendor and product ids, its strings, configurations, interfaces and endpoints; the CDC line coding handling (does the baud rate matter); the audio class version, directions, formats, rates and channel counts, in each of the stock's USB and SDR output modes; where the audio samples come from and go to (SAI2 buffers, DMA, a FIFO); anything that changes the descriptors at run time.
2. The same facts for UHSDR's device as our build has it, one table beside the stock's, and the list of changes our device needs to look like the stock's to the PC software.
3. `docs/stock-firmware.md` § USB (or a new short section): the stock's device in our own words, no stock bytes.

## Leave alone

No device, no `openocd`, no flashing, no builds. `firmware/`, `pmr171/`, the fork, `docs/hardware-reference.md` (the next job edits it from your table). CAT commands (cat-trace has them). Commit nothing from `vendor/` or `swd/`, no stock disassembly or byte dumps.

## Checks

- `make -C firmware check test` unchanged.
- Small commits, plain one-line messages, no trailers; push each (`git push -u origin usb-trace` the first time).
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.
- Running record: write `docs/reports/usb-trace.md` at your first commit and keep it current (findings with evidence and confidence, the two tables, a Next line with the exact next step). Commit it docs-only and push it in the same command as each commit, inside a command you run anyway, never a call of its own. A usage limit can stop you without warning, and the next job carries on from your last push.

## Done when

The checks pass on the final commit. Report at `docs/reports/usb-trace.md` (at most 60 lines): commits, the stock's device with confidence, UHSDR's beside it, the changes our device needs as a list the next job can take whole, what a device run would confirm (the PC's view of the ids), Next.

## After

The coordinator merges `usb-trace`, then the next item in `STATUS.md` § Pick up here.
