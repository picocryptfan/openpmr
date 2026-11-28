# eeprom-guard: our firmware never writes the serial EEPROM that holds the unit's calibration, and an SWD row saves the stock's copy

Agent: pmr171-dev, Opus high. Call budget 60, hard: keep the last 10 for the checks and the report. Written 28 Nov 2026 01:32 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force. Roadmap items 4 and 12 (`docs/roadmap.md`).

## Why

calib-format found that the unit's factory calibration (frequency, S-meter, voltmeter, PA bias, IQ, power per band, SWR coupling) is in UHSDR's config store on an I2C serial EEPROM, not in flash, so the SWD flash backup doesn't hold it. Upstream UHSDR's EEPROM detection writes test patterns into the chip and can write type bytes at addresses 0 and 1, and its config store writes every setting back on save. Our full firmware running once on the radio could overwrite the calibration with no copy to restore. This job closes that before any full-firmware run: no write path to the EEPROM on this board, and a read-only SWD row that saves the stock's own copy.

## Read only

- `docs/reports/calib-format.md` § The calibration (not in flash) and § What the fork needs (the probe at `0x0806e1a0`, the bus object `0x240020a4`, the 0x49A-byte cache at `0x2405d994`, the store byte at `0x2405d3a0+0x24e`).
- Fork, branch `pmr171`: `mchf-eclipse/misc/serial_eeprom.c` (`SerialEEPROM_24Cxx_DetectProbeHardware` at line 352 writes test signatures; `SerialEEPROM_Detect` at 482 can write type bytes at 0 and 1; the write functions at 246, 308, 553-612), `misc/config_storage.c` (`ConfigStorage_Init` at 178, the copy functions at 28-71 and 240-252), the `PMR171_BOARD` flash guard and its host test (find them by `PMR171_BOARD` in `misc/` and `mchf-eclipse/Makefile:208-236`).
- `tools/swd/run.py` (the row table, the guards, the record path), `tools/swd/test_run.py`, `docs/device-runs.md`. `tools/check-pmr171-layout.sh` (how the flash-guard check reads an ELF).
- `tools/boardchips/boardchips.py` header, for item 1.

## What the code does now

- `-DPMR171_BOARD` keeps UHSDR's config store in flash sectors 10-11 and refuses flash writes outside 10-13, but `ConfigStorage_Init` still probes for a serial EEPROM on `hi2c2`, and every EEPROM write path is linked in.
- The SWD runner has no row that reads the stock's EEPROM copy.

## What to change

Worktree `~/Work/pmr171-wt/eeprom-guard`, branch `eeprom-guard` here, with the fork at its `uhsdr/` on branch `eeprom-guard` from `origin/pmr171`. The coordinator makes both and sets the commit identity.

1. From the stock image: the EEPROM's bus (which I2C peripheral or soft bus `0x240020a4` belongs to, and its pins), its I2C address, the 24xx type the stock picks, and whether the stock's own probe writes to the chip. Evidence and confidence per fact; "unknown" with what was tried is an answer.
2. Fork, with `-DPMR171_BOARD`: no code writes the serial EEPROM. The detection probe never writes (detect by reading only, or don't detect), and every EEPROM write function either is left out of the image or goes through one guard that refuses all writes on this board. Reads stay possible for a later importer. Our config store stays in flash sectors 10-11. Upstream targets unchanged.
3. A build-time check, in `tools/check-pmr171-layout.sh` or beside it and run by `tools/build-uhsdr.sh firmware-pmr171`: it fails if the image can reach an EEPROM write (by symbol, or the guard's refusal in place). A host test of the guard if there is one. Negative test: it must fail on the OVI40 reference ELF.
4. `tools/swd/run.py eeprom-cache`: read-only, same guards, core not halted. Reads the store byte and the 0x49A-byte cache, saves them as a binary in the run's local record folder (`~/Work/pmr171-re/swd/runs/`, never committed) with its SHA-256, and prints only the size, the hash and the store byte, never the values. Tests against the stand-in, including a refusal when the store byte isn't the expected one.
5. `docs/device-runs.md`: the row, its place in the first session (after `stock-ram`, before any write row), that the flash backup doesn't hold the calibration, and that the cache may not be the whole chip (a full read needs code on the target: later, with the owner's OK).

## Leave alone

No device, no `openocd` beyond the stand-in, no flashing. No EEPROM importer yet (a later job, once the copy is saved). The boot-test image (it never touches I2C) stays as it is. `firmware/`, `pmr171/`. Commit nothing from `vendor/` or `swd/`, no stock disassembly or byte dumps, and no value from the unit's data.

## Checks

- The item 3 check passes on `firmware-pmr171` and fails on `build/uhsdr/fw-i40h7.elf` (copied in); `tools/build-uhsdr.sh both` unchanged (5 and 40 warnings); `firmware-pmr171-boot` passes; `python3 -I -m pytest -q tools/swd`; `make -C firmware check test`.
- `tools/build-uhsdr.sh` waits for other builds on its own; if it gives up (exit 3), run it once more, then report it.
- Small commits, plain one-line messages, no trailers; push each, in both repositories (`git push -u origin eeprom-guard` the first time).
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.

## Done when

All checks pass on the final commits. Report at `docs/reports/eeprom-guard.md` (at most 80 lines): commits in both repositories, the EEPROM's bus, address and type with confidence, how writes are shut off and how the check proves it, the new row, what an SWD read would settle, Next.

## After

The coordinator merges `eeprom-guard` into `master` here and `pmr171` in the fork. Then the main screen in the panel simulator (roadmap 7).
