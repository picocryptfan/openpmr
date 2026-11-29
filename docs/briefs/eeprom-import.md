# eeprom-import: the unit's calibration read from the serial EEPROM, never written

Agent: pmr171-dev, Opus high. Call budget 60, hard: keep the last 10 for the checks and the report. Written 28 Nov 2026 05:09 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force. Roadmap item 12 (`docs/roadmap.md`), release 0.2 (receive).

## Why

The unit's calibration (frequency, S-meter, voltmeter, PA bias, IQ, power per band, SWR coupling) lives in UHSDR's config store on the 24xx serial EEPROM at 7-bit 0x54 on the PH7/PH8 soft bus (calib-format, eeprom-guard, expander-bus). Our image keeps its settings in flash sectors 10-11 and starts from UHSDR's defaults, so it runs uncalibrated. This job reads the calibration once, read-only, and carries it into our settings. Our firmware never writes the EEPROM: the writers are compiled out and the bus refuses writes to 0x50-0x57.

## Read only

- `docs/reports/calib-format.md` § The calibration and § What the fork needs; `docs/reports/eeprom-guard.md` § The EEPROM; `docs/reports/expander-bus.md` § Bus protocol (the read call and its two-address-byte limit).
- `firmware/softi2c/`, `firmware/calib/`, `firmware/test/` (the simulated bus with its 24xx model that fails a test on any write cycle).
- Fork, branch `pmr171`: UHSDR's config store (`ConfigStorage_` functions; open by function), the descriptor table in `ui_configuration.c` (search the id names from calib-format), the `PMR171_BOARD` flash store glue, `drivers/pmr171/pmr171_expander_glue.c`, `tools/check-pmr171-eeprom.sh`.
- Stock image: `~/Work/pmr171-re/swd/dump-*/flash_2M.bin` from offset `0x20000`, linked at `0x08020000` (not `vendor/.../FW-NEW.bin`, which differs). Trace it with `tools/stock-ana.sh` (its header says how; it keeps the app copy outside the repositories).

## What the code does now

- The expander start-up runs at board start-up over `firmware/softi2c/`; nothing reads the EEPROM. UHSDR's EEPROM writers are compiled out under `PMR171_BOARD`, and `tools/check-pmr171-eeprom.sh` proves it in the image.

## What to change

Worktree `~/Work/pmr171-wt/eeprom-import`, branch `eeprom-import` here, the fork at its `uhsdr/` on branch `eeprom-import` from `origin/pmr171` (the coordinator makes both and sets the commit identity).

1. From the stock image, with evidence and confidence per fact ("unknown" is an answer): the probe and read at `0x0806e1a0` (the bus object `0x240020a4` against the soft bus, the address width, the read size and chunking, the signature or version check and what the stock does when it fails); which of the stock's 588 ids carry the calibration flag beyond those calib-format lists; the stock's band order for the power ids 97-131 against UHSDR's.
2. `firmware/eepromcal/`: portable C11. Given an image buffer, check the signature and extract each calibration id with its range: a value out of range or missing keeps UHSDR's default and is flagged; the power ids are mapped to UHSDR's band order. Host tests on made-up images only: a good image, a bad signature (nothing imported), out-of-range values, a short read, the band mapping; the read runs over the simulated bus, whose EEPROM model fails the test on any write cycle.
3. Fork, under `PMR171_BOARD`: after the expander start-up, read the image once through `softi2c`'s write-then-read and import it into UHSDR's settings while a new setting, "calibration imported" (the next free id, unset by default), is unset; set it after a good import, so our store wins after that. A failed read or bad signature imports nothing and leaves the setting unset. The EEPROM check still passes, and also confirms the read path contains no write call to 0x50-0x57.
4. `docs/hardware-reference.md` (the EEPROM read, in our own words) and `docs/stock-firmware.md` if the calibration list grows.

## Leave alone

No device, no `openocd`, no flashing. No EEPROM write of any kind, and no change to the bus's refusal or the compiled-out writers. No real calibration or user-store values in any file, commit, test or message: tests use made-up values. A menu item to re-import (Next). TX keying, `pmr171/`, `tools/panelsim/` (it must still pass). Commit nothing from `vendor/` or `swd/`, no stock disassembly or byte dumps.

## Checks

- `make -C firmware check test`, the new tests included.
- `tools/build-uhsdr.sh both` unchanged (5 and 40 warnings); `firmware-pmr171` passes the layout, EEPROM and full pin checks with no more than 39 warnings; `firmware-pmr171-negtest` still fails its pin check as it should; `firmware-pmr171-boot` passes. Start builds only through `tools/build-uhsdr.sh`; if one gives up (exit 3), run it once more, then report it.
- `~/Work/.venv/bin/python -I tools/panelsim/check.py` passes, 5/5 scenes; `tools/pinmap/check.py`.
- Small commits, plain one-line messages, no trailers; push each, in both repositories (`git push -u origin eeprom-import` the first time).
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.
- Running record: write `docs/reports/eeprom-import.md` at your first commit and keep it current (findings with evidence and confidence, items done with their commits, a Next line with the exact next step); commit it docs-only and push it in the same command as each commit, and at least every 10 calls while tracing, inside a command you run anyway, never a call of its own. A usage limit can stop you without warning, and the next job carries on from your last push.

## Done when

All checks pass on the final commits. Report at `docs/reports/eeprom-import.md` (at most 80 lines): commits in both repositories, the read and signature with confidence, the ids imported and the band mapping, how the import runs once and how writes stay impossible, what the `eeprom-cache` SWD row would confirm, Next.

## After

The coordinator merges `eeprom-import`, then the next item in `STATUS.md` § Pick up here.
