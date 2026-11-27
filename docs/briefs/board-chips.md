# board-chips: the PMR-171's chips, clock tree and power control, from the stock image

Agent: pmr171-dev, Opus high. Call budget 60, hard: keep the last 10 for the checks and the report. Written 27 Nov 2026 19:25 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force. Roadmap items 2 and 6 (`docs/roadmap.md`).

## Why

Receive hinges on the RF chain, and UHSDR expects a different front end; the first boot needs the right clock tree and any power-hold line. No device run is allowed yet, so this job reads them out of the stock image. Before: `docs/reports/pin-map.md`.

## Read only

- `docs/pin-map.md` § TX-side pins, § Pins with more than one setup, § Limits, and the Pin table rows you need; `docs/reports/pin-map.md` § Result and § Next.
- `tools/pinmap/pinmap.py`: its header and the functions that find HAL calls by structure (reuse them; don't rewrite).
- `docs/hardware-reference.md` § Hardware.
- UHSDR source, read-only in the main checkout `~/Work/pmr171-open-source/uhsdr/mchf-eclipse/`: `basesw/ovi40-h7/Src/main.c` (`SystemClock_Config`), `basesw/ovi40-h7/Inc/stm32h7xx_hal_conf.h:119` (`HSE_VALUE` 16 MHz), `hardware/uhsdr_board.c`, and the oscillator and codec drivers (find them by symbol).

## What the code does now

- `master` `accbeb6`: `tools/pinmap/` lists every GPIO setup in an STM32H7 image; `check.py` matches 84 of 85 OVI40 pins on the reference ELF.
- From `docs/pin-map.md`: SPI2 on PI1-PI3, SPI3 on PC10-PC12 (OVI40 used them for codec I2S), SPI4 on PE2/PE6 with PD2, PD3 and PG3 (the display, most likely), SPI6 on PG12-PG14 (PG13/PG14 also set up as Ethernet RMII). No hardware I2C pins are set up (PB6/PB7 are USART1, PB10 a plain output), so any I2C chip is bit-banged or absent. 21 outputs have no traced use.
- Stock image: `~/Work/pmr171-re/swd/dump-*/flash_2M.bin` from offset `0x20000`, linked at `0x08020000`. Reference: `build/uhsdr/fw-i40h7.elf` in your worktree (copied in). `~/Work/.venv` has capstone; unicorn was removed and may be installed again if a route needs it.

## What to change

Branch `board-chips` from `origin/master`, worktree `~/Work/pmr171-wt/board-chips`. This repo only.

1. For each SPI bus and any bit-banged serial bus: what the stock firmware sends (init sequences, register addresses, ID reads, word sizes) and the chip it fits, with evidence and confidence (two anchors, one, guess), and for each chip the marking to look for on a board photo. The RF synthesizer or transceiver, band and filter switching, attenuator, codec control and display controller come first.
2. Clock tree: the HSE frequency the stock assumes, the PLL settings, SYSCLK, and the kernel clocks for SAI, SPI, USB and ETH, beside our OVI40 build's.
3. Power: any output the stock sets early in startup to hold power, the battery ADC channel, what the power button does.
4. A tool under `tools/` with a check on the reference ELF: its decoded clock settings must match `SystemClock_Config`, and its bus decoding must find the OVI40 build's known codec or oscillator writes. One command, exit 0 only on a match.
5. Results in `docs/hardware-reference.md` § Hardware (a chips table, a clocks line, a power line, replacing guesses with evidence) and in `docs/pin-map.md` rows whose use you trace.

## Leave alone

No device, no `openocd`. The fork, `firmware/`, `pmr171/`. Commit nothing from `vendor/` or `swd/`, and no stock disassembly, decompiled code or byte dumps: facts, addresses and our own words only. Nothing written in `~/Work/pmr171-re`. Docs describe features plainly, with no legal commentary (`CLAUDE.md`).

## Checks

- The item 4 check and `~/Work/.venv/bin/python -I tools/pinmap/check.py` pass; `make -C firmware check test` passes.
- Small commits, plain one-line messages, no trailers; push each (`git push -u origin board-chips` the first time).
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.

## Done when

- The item 4 check passes on the final commit; every SPI bus has a named chip or a stated "unknown" with what was tried.
- Report at `docs/reports/board-chips.md` (at most 80 lines): commits, the chips table with confidence, clocks, power, what a board photo or SWD read would settle, Next.

## After

The coordinator merges `board-chips` into `master`, then the next roadmap item that needs no device.
