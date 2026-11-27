# rf-switch: the PMR-171's band, filter, PA and TX/RX switching and its RF path, from the stock image

Agent: pmr171-dev, Opus high. Call budget 60, hard: keep the last 10 for the checks and the report. Written 27 Nov 2026 23:22 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force. Roadmap items 10 and 20 (`docs/roadmap.md`), groundwork for both.

## Why

Receive needs the right filters switched in, and the TX bound (TX only inside what the filters and PA cover, not a setting) needs the real filter edges. No device run is allowed yet, so this job reads the switching and the RF path out of the stock image. A wrong bit could key the PA: every TX-side finding is marked "confirm by SWD before driving". Before: `docs/reports/board-chips.md`, `docs/reports/board-io.md`.

## Read only

- `docs/reports/board-chips.md` and `docs/reports/board-io.md` (both whole, under 80 lines each); `docs/pin-map.md` § TX-side pins; `docs/hardware-reference.md` § Hardware.
- `tools/boardchips/boardchips.py` and `tools/boardio/`: headers and the functions you reuse (import or subclass; don't rewrite).
- UHSDR source, read-only in the main checkout `~/Work/pmr171-open-source/uhsdr/mchf-eclipse/`: `drivers/ui/radio_management.c:1119-1140` (the band filter table, upper edges 4, 8, 16 and 32 MHz) and the function that applies it (find it by `mchf_rf_bandFilters`); the band pin writes in `basesw/ovi40-h7/Src/gpio.c`.

## What the code does now

- `master` `9f3b976`: `tools/pinmap/`, `tools/boardchips/`, `tools/boardio/`, each with a check on the reference ELF that passes.
- Known (board-chips, board-io): eight 16-bit I2C GPIO expanders (PCA9555 class) at 0x40-0x4E on a soft I2C bus (PH7 clock, PH8 data), with cached-output objects in RAM at `0x24000b20`. Expander 0 bit 5 resets the display; expander 0 bits 6-7 and expander 3 bits 0-1 are key inputs. A BK4819 FM/AM transceiver on SPI2 (select PB13). A device on SPI4 (select PB10, 3 MHz, 24-bit words picked from a frequency table), probably a PLL. TX-path GPIO candidates: PA9 and the PB1 writer (`docs/pin-map.md` § TX-side pins).
- Stock image: `~/Work/pmr171-re/swd/dump-*/flash_2M.bin` from offset `0x20000`, linked at `0x08020000`. Reference: `build/uhsdr/fw-i40h7.elf` in your worktree (copied in).

## What to change

Branch `rf-switch` from `origin/master`, worktree `~/Work/pmr171-wt/rf-switch`. This repo only.

1. Expander output bits: for each expander and bit the stock firmware writes, its function (band filter, low-pass filter, attenuator, preamp, RX/TX relay, PA enable or bias, antenna HF or VHF/UHF, other), with evidence and confidence (two anchors, one, guess). TX-side ones marked "confirm by SWD before driving".
2. Band and filter tables: each filter bank's frequency edges and the bit pattern that selects it, for RX and for TX, from the tables the frequency-set code uses. These edges become the TX bound table (roadmap 20).
3. The RF path: which chip and path serve which frequency range (the BK4819 for VHF/UHF FM, the HF path through the SPI4 device and the SAI codecs, or whatever the code shows), found from where the frequency-set code branches.
4. The SPI4 device: its register layout and how a frequency becomes register words; the chip it fits, with confidence and the marking to look for. "Unknown" with what was tried is an answer.
5. The TX/RX sequence: the order of writes when keying and unkeying (pins and expander bits), with any delays.
6. The tool: extend `tools/boardchips/` or `tools/boardio/`, or add `tools/rfswitch/`, with a check on the reference ELF that must find UHSDR's band filter table (the four edges above) and the OVI40 band pin writes. One command, exit 0 only on a match.
7. Results in `docs/hardware-reference.md` § Hardware (an RF path line, the expander bit table, the filter table, the TX/RX sequence) and in the `docs/pin-map.md` rows whose use you trace.

## Leave alone

No device, no `openocd`. The fork, `firmware/`, `pmr171/`. Commit nothing from `vendor/` or `swd/`, and no stock disassembly, decompiled code or byte dumps: facts, addresses, register tables and our own words only. Nothing written in `~/Work/pmr171-re`. Naming the keys is a later job: note what you meet. Docs describe features plainly, with no legal commentary (`CLAUDE.md`).

## Checks

- The item 6 check and the checks in `tools/boardio/`, `tools/boardchips/` and `tools/pinmap/` (each run with `~/Work/.venv/bin/python -I`) pass; `make -C firmware check test` passes.
- Small commits, plain one-line messages, no trailers; push each (`git push -u origin rf-switch` the first time).
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.

## Done when

- The item 6 check passes on the final commit; every expander bit the stock firmware writes has a function or "not traced"; the filter table has edges or a stated reason it doesn't.
- Report at `docs/reports/rf-switch.md` (at most 80 lines): commits, the RF path, the expander bit table with confidence, the filter edges, the SPI4 device, the TX/RX sequence, what a board photo or SWD read would settle, Next.

## After

The coordinator merges `rf-switch` into `master`, then the TX bound table (20) or the key names, whichever the results favour.
