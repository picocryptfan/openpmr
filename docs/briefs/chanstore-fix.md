# chanstore-fix: the review's fixes to the channel store, so an image with it can be flashed

Agent: pmr171-dev, Opus high. Call budget 60, hard: about 10 for the boot probe and the MPU, 4 for the copy in TX, 4 for the ECC flags, 8 for the save errors, 6 for wear, 6 for the layout rule, 4 for the extension accessor, 4 for the fault handler, the last 14 for the builds, the checks and the report. Items are in priority order: if calls run short, the last ones go undone. Written 30 Nov 2026 00:03 UTC by the coordinator. Owner's rules (`CLAUDE.md`): our firmware never erases or writes flash sectors 0, 14 or 15, or the serial EEPROM; no flash write without the owner's OK and a tested restore; TX stays inside the filters' and PA's bound. Roadmap 17, 47.

## Why

`chanstore-review` (`docs/reports/chanstore-review.md`) found the store never reaches sectors 0, 14 or 15 or the EEPROM, but two faults block flashing: a word torn by a power cut can hang every boot in `HardFault_Handler` with only SWD to recover, and a copy of up to 4000 programs can run during TX while the TX protection waits. Saves can also be lost with no word, uploads wear the flash for nothing, and a layout change wipes the operator's channels. Any image built from the fork's `pmr171` runs this store at its first boot, so nothing is flashed until this job is merged and re-read.

## Read only

- `docs/reports/chanstore-review.md` (all: the findings, the host tests, the device runs), `docs/reports/channels-store.md`, `docs/reports/channels-proto.md` (store layout 2, skip in the flags word), `docs/reports/tx-fixes.md` (the unkey order).
- `firmware/chanstore/` and its test, `firmware/calib/`, `firmware/cat/` (0x40), `firmware/oproto/` (MEM_SET, CHAN_SET).
- Fork, branch `pmr171`: `Pmr171Chan_*`, `uhsdr_flash.[ch]`, `uhsdr_board.c` (`is_ram_at`), the fault handlers, `main.c`'s MPU set-up; open by function.
- ST's RM0433 and the H743 datasheet only if the owner has put them in `~/Work/pmr171-docs/` (read with `pdftotext` into your tmp, never committed); otherwise no download: build fixes that are right whatever the chip does, and list the facts that stay unchecked.

## What to change

Worktree `~/Work/pmr171-wt/chanstore-fix`, branch `chanstore-fix` here, the fork at its `uhsdr/` on branch `chanstore-fix` from `origin/pmr171` (the coordinator makes both and sets the commit identity). Fork changes under `PMR171_BOARD`.

1. Finding 1: every read of sectors 12-13 at boot goes through a probe (FAULTMASK and `BFHFNMIGN` around the load, then the bank's double-error flag and the bus fault status), so a faulting word counts as torn: a torn header is a bad header, a faulting entry is skipped, a half-erased sector is dirty. Bank 2 (sectors 8-15, where nothing is linked) is made non-cacheable in the MPU, which also closes finding 6; say what else reads bank 2 and that it still works.
2. Finding 2: a copy needs `may_erase` like an erase; without it a save that needs one gives `CHS_BUSY` and programs nothing.
3. Finding 5: bank 2's ECC flags are cleared before each program and erase, and counted.
4. Finding 3: the backend's `store` returns the store's code. CAT 0x40 answers with the stock CAT's own refusal if the trace shows one (otherwise say so and leave 0x40's answer); MEM_SET and CHAN_SET send `OP_ERROR` with a "not stored" code, added to `docs/protocol.md`'s error codes; the radio's screen shows "not saved"; a ninth waiting save is refused, not dropped.
5. Finding 4: a save equal to the stored record writes nothing. Redo the wear table with the extension entries; if a heavy user still passes the chip's rating in ten years, the smallest change that brings it under, with the figure.
6. Finding 7, the layout rule: a header with our magic and a good CRC is never erased by a mismatch; a store of another layout opens read only and saves are refused with their own code until a migration exists; the import runs only when neither sector holds our magic. Write the rule into `docs/hardware-reference.md` § flash map.
7. The extension accessor: get and set a channel's extension through `chanstore`, so `channels-ui` can move skip out of the flags word.
8. The fault handlers: today a fault loops at `b .` with no watchdog. Say from the code whether the PTT and PA pins stay keyed while it loops. Change them to drive the TX pins to RX in the unkey order and reset, with a counter in a no-init RAM word: after three faults in a row at boot, the radio boots with the channel store closed (read only, a note on the screen) instead of looping.
9. Finding 8: one line in `docs/hardware-reference.md` corrects the stall (nothing is linked in bank 2: a flash write holds up the main loop, not code fetches); finding 9: the import skips records whose frequency or mode is out of range, with its count.

## Tests

`make -C firmware test` with every case in the review's § Host tests, one for each of items 2 and 4-7, and the CAT and oproto tests for the refusal. Items 1, 3 and 8 are fork glue: say for each what the review's device runs would show.

## Leave alone

No device, no `openocd`, no flashing. Sectors 0, 14 and 15 and the serial EEPROM: never written, as now. `firmware/txpolicy/` and the TX check. The protocol's frame and message layouts, apart from the new error code. The stock CAT's wire formats. Commit nothing from `vendor/` or `swd/`, none of ST's documents, no stock disassembly or byte dumps, no values from this unit.

## Checks

- `make -C firmware check test`; `make -C firmware hamlib`; `~/Work/.venv/bin/python -m pytest -q` in `pmr171/`; `node --test web/test/`; `tools/pinmap/check.py` after the builds (keep the build folder until it has run); `~/Work/.venv/bin/python -I tools/panelsim/check.py`.
- `tools/build-uhsdr.sh both` unchanged (5 and 38 warnings). `firmware-pmr171` passes the layout, EEPROM and full pin checks with no more warnings than at the merge base, each new one seen and named in the report. `firmware-pmr171-negtest` fails its pin check on all 5 cases. `firmware-pmr171-boot` passes with 4. Start builds only through `tools/build-uhsdr.sh`; if one gives up (exit 3), run it once more, then report it. Waiting for a build: one call that returns when it ends; past 10 minutes, hand back with the run's pid and log.
- Never commit build files (`.d`, `.Td`, `.o`, anything a build writes); if a build deletes a tracked file, say so and leave it.
- Run anything that can loop under `timeout`. Before handing back, list the processes in your worktree and stop yours by pid.
- Small commits, plain one-line messages, no trailers; push each, in both repositories (`git push -u origin chanstore-fix` the first time). Docs in commits of their own.
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.
- Running record: write `docs/reports/chanstore-fix.md` at your first commit and keep it current (items done with their commits, the warnings, a Next line), inside a command you run anyway.

## Done when

All checks pass on the final commits. Report at `docs/reports/chanstore-fix.md` (at most 50 lines): commits in both repositories, each finding with its fix and its test, the wear table, the chip facts still unchecked, the flash and RAM the image grew by, the device runs in order (each needs the owner's OK: it writes flash), Next.

## After

The coordinator merges `chanstore-fix` (fork first), then an Opus xhigh read of the probe, the fault handler and the layout rule before any image with the store is flashed.
