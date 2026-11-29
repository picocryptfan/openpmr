# uart-trace: what each of the stock's serial ports carries

Agent: pmr171-dev, Opus high. Call budget 55, hard: about 12 for the port map, 10 for the CAT links, 10 for GPS, 10 for Bluetooth, 3 for the network pointer, 4 for the doc, the last 6 for the checks and the report. Written 29 Nov 2026 17:32 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force. Roadmap items 17, 28, 38, 39 and 40 (`docs/roadmap.md`).

## Why

The stock speaks CAT over USB-C, RS-232 on the ACC connector, Bluetooth and the network (`docs/hardware-reference.md` § CAT protocol), and reads a GPS. `docs/pin-map.md` found five serial ports set up (USART1 on PB6/PB7, USART2 RX on PA3, USART3 on PD8/PD9, UART4 TX on PH13, UART7 on PF6/PF7) and the Ethernet RMII pins, and cat-trace found CAT port numbers 0-4 without knowing which physical link each is (`docs/reports/cat-trace.md`, line 9). Our firmware has CAT on USB only. Before CAT reaches the other links, and before GPS or Bluetooth apps, we need to know which port carries what. This job changes no code.

## Read only

- `docs/pin-map.md`: search "USART", "UART", "RMII", "PE3"; `docs/reports/cat-trace.md` (the ports line and § Next); `docs/stock-firmware.md`: search "RS232", "Bluetooth", "GPS", "network"; read those ranges only.
- Fork, branch `pmr171` (read only, `~/Work/pmr171-open-source/uhsdr/`): which UARTs UHSDR's ovi40-h7 tree sets up and for what (open by function), to tell UHSDR's leftovers from the stock's own.
- Stock image: `~/Work/pmr171-re/swd/dump-*/flash_2M.bin` from offset `0x20000`, linked at `0x08020000` (not `FW-NEW.bin`, which differs), with `tools/stock-ana.sh` (STOCK_ANA_DIR=~/Work/pmr171-ana). Start from each port's `HAL_UART_Init` (baud, format), its receive set-up (DMA or interrupt, buffer), and who reads the buffer. Strings help: NMEA sentence names (`$GP`, `$GN`, `RMC`, `GGA`), AT commands, `PMR-171-BT`.

## What to change

Worktree `~/Work/pmr171-wt/uart-trace`, branch `uart-trace` here; the fork is not changed and nothing is built (the coordinator makes the worktree and sets the commit identity).

1. The port map, with evidence and confidence per fact ("unknown" is an answer): for each serial port, its pins, baud and format, DMA or interrupt, buffer size, and what it carries (CAT, GPS, Bluetooth, a debug console, an expansion header, nothing). Tie cat-trace's CAT port numbers 0-4 to physical links.
2. CAT links: for RS-232 and Bluetooth SPP, whether the frames and replies are the same as on USB-C, any extra handshake or mode switch (cat-trace's USART1 special frames 04 00 00 and 04 00 01), and how the stock picks the reply port.
3. GPS: the port, baud, which sentences it parses and what it keeps (time, position, speed, heading, altitude), the PPS input if any (a pin set up as an interrupt), and what GPS pass-through sends where (SET › GPS_TRANS).
4. Bluetooth: the module's port and baud, the set-up it sends at boot (name, mode, pairing), how it carries audio (a serial stream, a PCM or I2S link on SAI pins, or none in this image), and BLE if found.
5. Network: one paragraph only: the PHY's reset and MDIO address if quick to find, the stack (strings), and the TCP port for CAT (hardware-reference says 8081: check it). The rest goes in Next.
6. `docs/stock-firmware.md`: the port map and what each link does, in our own words; `docs/reports/uart-trace.md`: the evidence.

## Leave alone

No device, no `openocd`, no flashing, no builds. `firmware/`, `pmr171/`, the fork, `docs/hardware-reference.md` (another job edits it; the next glue job takes your facts there). Commit nothing from `vendor/` or `swd/`, no stock disassembly or byte dumps, no values from this unit (no Bluetooth address, no GPS position).

## Checks

- `make -C firmware check test` unchanged.
- Small commits, plain one-line messages, no trailers; push each (`git push -u origin uart-trace` the first time).
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.
- Running record: write `docs/reports/uart-trace.md` at your first commit and keep it current (findings with evidence and confidence, the port table, a Next line with the exact next step). Commit it docs-only and push it in the same command as each commit, inside a command you run anyway, never a call of its own. A usage limit can stop you without warning, and the next job carries on from your last push.

## Done when

The checks pass on the final commit. Report at `docs/reports/uart-trace.md` (at most 70 lines): commits, the port table with confidence, each link's findings, what our firmware needs for CAT on RS-232 and Bluetooth (a list the next job can take whole), what a device run would confirm, Next.

## After

The coordinator merges `uart-trace`, then the next item in `STATUS.md` § Pick up here.
