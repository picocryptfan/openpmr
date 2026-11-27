# pin-map: the PMR-171's GPIO pin map, from the stock image, for the board support jobs

Agent: pmr171-dev, Opus high. Call budget 60, hard: keep the last 10 for the checks and the report. Written 27 Nov 2026 18:56 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force.

## Why

Running all of the radio's hardware needs every pin: display, keys and encoders, audio codec, RF band and filter switching, PA and TX keying. No device run is allowed yet (`STATUS.md` Waiting on me 2), so this job reads the pin setup out of the stock image. A wrong pin on the TX side could key the PA, so every pin carries its evidence and the TX-side ones are marked for an SWD check before any firmware drives them. Before: `docs/reports/bsp-flash.md`.

## Read only

- `docs/hardware-reference.md` § Hardware (peripheral map) and § Known gaps.
- `~/Work/pmr171-re/tools/README.md`; the headers of `cfg.py` and `names.py` there; `~/Work/pmr171-re/notes/source_manifest.txt` (the stock image's `__FILE__` names).
- UHSDR source, read-only in the main checkout `~/Work/pmr171-open-source/uhsdr/mchf-eclipse/`: `hardware/board_configs/UHSDR_UI_ovi40_config.h` and the RF board configs beside it; the H7 GPIO setup (search `HAL_GPIO_Init` under `src/` and `hardware/`).

## What the code does now

- Stock image: the app in the SWD backup, `~/Work/pmr171-re/swd/dump-*/flash_2M.bin` from offset `0x20000` (linked at `0x08020000`, reset `0x080303e9`), V3.7.6, a UHSDR 2.12.2 derivative (`UHSDR-ForQ900-H7-V6-171`). Local only.
- Reference: `build/uhsdr/fw-i40h7.elf` in your worktree (copied in; same upstream 2.12.2, OVI40 H7, with symbols, linked at `0x08060000`).
- Tools: `~/Work/.venv` has capstone 5.0.7 (no unicorn, no pyelftools). `~/Work/pmr171-re/work/cfg.pkl` is an earlier function and call graph of a stock image: check which image it came from before using it.
- No pin-level data exists yet: `docs/hardware-reference.md` names peripherals only.

## What to change

Branch `pin-map` from `origin/master` (`231778c`), worktree `~/Work/pmr171-wt/pin-map`. This repo only; the fork isn't touched.

1. `tools/pinmap/` (a script, run with `~/Work/.venv/bin/python -I`): takes an image and its load address, prints every GPIO pin it configures (port, pin, mode, alternate function and so the peripheral, pull, output type, initial level) with the code address that sets it.
2. Its check: run on the reference ELF it must reproduce the OVI40 pins from `UHSDR_UI_ovi40_config.h` and the RF configs. One command, exit 0 only at your stated match rate; report the rate and every miss.
3. `docs/pin-map.md`: the PMR-171 pin table. Per pin: port and pin, setup, use, evidence (code address, plus the UHSDR function or string it matches), confidence (two anchors, one, or guess). A separate list of TX-side pins (PTT, PA enable or bias, TX/RX switching, band filters) marked "confirm by SWD before driving". Pins that differ from OVI40 marked as such.
4. If calls allow, at most 10: does the stock bootloader (sector 0, reset `0x0800d479`) check the app before jumping to `0x08020000` (CRC, length, header, magic word)? Answer with addresses, or "not found" and what was looked at. This is `docs/stock-firmware.md` gap 7.

## Suggested approach

Your call. The pins are set by `HAL_GPIO_Init` calls with constant init structures and by direct writes to the GPIO registers (H7: ports A-K at `0x58020000 + 0x400 * n`); levels by `BSRR` writes. `__FILE__` strings and calls into known HAL functions anchor which driver a pin belongs to. Emulating the init functions is fine if a pure-Python route works; installing unicorn into `~/Work/.venv` is allowed if needed.

## Leave alone

No device, no `openocd`, nothing near the radio. The fork, `firmware/`, `pmr171/`. Commit nothing from `vendor/` or `swd/`, and no stock disassembly, decompiled code or byte dumps: tables of facts, addresses and our own words only. Nothing written in `~/Work/pmr171-re`.

## Checks

- The reference-ELF check from item 2 passes. `make -C firmware check test` still passes (it shouldn't change).
- Small commits, plain one-line messages, no trailers; push each (`git push -u origin pin-map` the first time).

## Done when

- The item 2 check passes on the final commit; `docs/pin-map.md` covers every pin the stock image sets, with the TX-side list.
- Report at `docs/reports/pin-map.md` (at most 80 lines): commits, the check's match rate, pin counts by confidence, the TX-side list, the gap 7 answer if reached, Next.

## After

The coordinator merges `pin-map` into `master`, then the display job.
