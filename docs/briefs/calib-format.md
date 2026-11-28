# calib-format: the stock firmware's settings and calibration in sectors 14-15, and a read-only parser

Agent: pmr171-dev, Opus high. Call budget 70, hard: keep the last 10 for the checks and the report. Written 28 Nov 2026 01:10 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force. Roadmap item 12 (`docs/roadmap.md`), groundwork for 13 (IQ balance), 16 (meters) and 21 (power steps).

## Why

Each radio's factory calibration (frequency, voltage, S-meter, and whatever else the stock keeps) lives in flash sectors 14-15, which our firmware never erases or writes. To receive and transmit as well as the stock does, our firmware must read that data in the stock's own format. This job finds the format from the stock image, checks it against the local backup, and adds a portable read-only parser. No device run is allowed yet.

## Read only

- `docs/reports/bsp-flash.md` (the flash layout table); `docs/stock-firmware.md` § 6 (calibration and settings storage) and gap 8.
- `docs/reports/board-chips.md` § the SPI NOR and the expanders (the stock may keep a copy of settings off-chip).
- `tools/boardchips/boardchips.py` and `tools/pinmap/pinmap.py`: headers (disassembly, constant propagation, call sites); import, don't rewrite.
- `firmware/Makefile`, one module (`firmware/txpolicy/`) for the style, `firmware/test/`.
- Stock image: `~/Work/pmr171-re/swd/dump-*/flash_2M.bin` from offset `0x20000`, linked at `0x08020000`; sectors 14-15 of the same backup hold this unit's data (`0x081C0000`-`0x081FFFFF`, offset `0x1C0000`).

## What the code does now

- Nothing in this repository or the fork reads sectors 14-15. `-DPMR171_BOARD` keeps UHSDR's own config store in sectors 10-11 and refuses flash writes outside 10-13.
- The stock's calibration screens are not found yet (gap 8); strings name "dBm calibrate", "Factory Reset" and "factory setup".

## What to change

Branch `calib-format` from `origin/master`, worktree `~/Work/pmr171-wt/calib-format`. This repo only.

1. From the stock image: every read and write of `0x081C0000`-`0x081FFFFF` (literal addresses, flash erase and program calls, copies into RAM), and how the stock saves (whole-sector rewrite, records appended, two copies, a mirror in the SPI NOR or the "EEPROM" the notes name).
2. The format: magic or version words, each field's offset, size, type and units, checksums and how they're computed, and which fields are settings and which calibration. For each calibration field, the feature that uses it (frequency reference, S-meter, battery voltage, TX power per band, IQ balance, or other), found from the code that reads it. Evidence and confidence (two anchors, one, guess) per field; "unknown" is an answer.
3. The calibration screens and the keys that open them, if the code shows them (gap 8).
4. `tools/calib/`: `calib.py <backup>` decodes the region and prints the fields to stdout only, verifying any checksum; never writes the values anywhere. Its check (`tools/calib/check.py`, run with `~/Work/.venv/bin/python -I`) must pass on synthetic records the test builds itself, and on the local backup when it's present (checksums and magic only, nothing printed from it).
5. `firmware/calib/`: portable C11, no hardware, no flash access: parse a caller's buffer in the stock format into a struct, refusing a bad magic, version or checksum with a reason. Host tests in `firmware/test/` on synthetic records, wired into `make -C firmware check test`.
6. Results in our own words in `docs/hardware-reference.md` (a calibration line) and `docs/stock-firmware.md` § 6 and gap 8.

## Leave alone

No device, no `openocd`. The fork, `pmr171/`. Nothing written in `~/Work/pmr171-re`. Commit nothing from `vendor/` or `swd/`, and no stock disassembly, decompiled code or byte dumps. No value from this unit's sectors 14-15 in any committed file, report or commit message: the format only. Docs describe features plainly, with no legal commentary (`CLAUDE.md`).

## Checks

- `tools/calib/check.py` passes; the checks in `tools/boardchips/` and `tools/pinmap/` still pass; `make -C firmware check test` passes.
- Before any heavy job, check that no other build runs on the machine (make, ninja, a compiler); if one does, wait in a loop capped at 20 minutes that says why it gave up.
- Small commits, plain one-line messages, no trailers; push each (`git push -u origin calib-format` the first time).
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.

## Done when

The checks pass on the final commit; every field the stock reads from sectors 14-15 has a meaning or "unknown". Report at `docs/reports/calib-format.md` (at most 80 lines): commits, how the stock stores and saves, the field table with confidence, the checksum, the calibration screens, what the fork needs to use it (roadmap 13, 16, 21), what an SWD read would settle, Next.

## After

The coordinator merges `calib-format` into `master`. Then the main screen in the panel simulator (roadmap 7).
