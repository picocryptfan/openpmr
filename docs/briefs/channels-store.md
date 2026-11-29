# channels-store: channels that survive power-off, in sectors 12-13, with the stock's channels carried over

Agent: pmr171-dev, Opus high. Call budget 55, hard: about 14 for the store and its power-cut tests, 6 for the first-boot import, 8 for the glue, 6 for the USB messages, the last 21 for the builds, the checks and the report. Items are in priority order: if calls run short, the last ones go undone. Written 29 Nov 2026 22:55 UTC by the coordinator. Owner's request (29 Nov 2026): "make sure we have a channel programming built in". Owner's decisions: `STATUS.md` § Decisions in force. Roadmap 17 and 49.

## Why

Today the fork keeps channels in a RAM table that starts empty (`pmr171_cat_glue.c`, "channel storage: RAM only for now"): the stock PC software can write channels over CAT 0x40 and 0x41, and they are gone at power-off. Sectors 12-13 are spare and inside the flash guard's window (`docs/reports/bsp-flash.md` § Final memory map). The owner's own channels sit in the stock's block in sector 14, which our firmware may read but never write.

## Read only

- `docs/reports/bsp-flash.md` and `docs/reports/store-h7.md` (the H7 flash rules, the guard, bank 2), `docs/reports/chan-trace.md` if it merged before you, `docs/reports/scan-memories.md` § MEM mapping, `docs/reports/oproto-usb.md` (the USB dispatch), `docs/reports/channels-proto.md` if it merged before you (the coordinator says).
- `firmware/channel/`, `firmware/calib/` (the sector-14 parser), `firmware/memmap/`, `firmware/oproto/`, `firmware/Makefile`.
- Fork, branch `pmr171`: `drivers/pmr171/pmr171_cat_glue.[ch]`, `misc/v_eprom/pmr171_flash_guard.h`, `uhsdr_flash.[ch]`, UHSDR's power-off save path, open by function.

## What to change

Worktree `~/Work/pmr171-wt/channels-store`, branch `channels-store` here, the fork at its `uhsdr/` on branch `channels-store` from `origin/pmr171` (the coordinator makes both and sets the commit identity). Fork changes under `PMR171_BOARD`; the plain `firmware` build stays as upstream.

1. `firmware/chanstore/` (new, portable C11, no allocation, host-tested against a fake flash): the model's channel count and record size from a table keyed by model id; records read straight from the memory-mapped flash, with at most 8 KB of RAM for an index. An edit appends the record (whole 32-byte flash words on the H7) and never erases; when a sector fills, the live records are copied to the other sector and only then is the full one erased. A sequence number and a CRC on each record and each sector header, so a power cut at any step leaves the last good copy of every channel. Host tests: a cut at every program and erase step of a save and of a compaction, a torn flash word, a blank store, both sectors valid, a bad CRC skipped. Sectors 12 and 13 only, through the flash guard, and the store refuses 10 and 11 itself (UHSDR's config store). Say how many edits a sector takes before it is erased, and the erase count after ten years of 50 edits a day against the H7's 10,000 cycles.
2. First boot: when our store is blank and sector 14 holds a valid stock block (`firmware/calib`), copy its 1000 channels in once, reading sector 14 only. A menu item imports them again on purpose, asking first. Host test with a made-up stock block, never this unit's.
3. The glue: `chan_backend` load and store on the new store instead of the RAM table, so 0x40, 0x41 and 0x44 read and write channels that survive power-off. Writing bank 2 stalls code that runs from bank 2 (part of the app is in sectors 8-9): measure or bound the stall from the reference manual, never erase during TX, and say where an erase can't hurt the audio. A save that is still waiting is written in the power-off path.
4. Over USB: MEM_GET and MEM_SET through `memmap` in the open protocol's dispatch, capability bit 6; and the channel messages with capability bit 9 if `channels-proto` merged before you.
5. `docs/hardware-reference.md`: sectors 12-13 as the channel store, one line; `docs/install.md` § What each way keeps, if it lists the stores.

## Leave alone

No device, no `openocd`, no flashing. Sectors 0-11, 14 and 15 and the serial EEPROM are never written; sector 14 is read only. UHSDR's config store code. The stock CAT's wire formats. The channel mode on the radio (job `channels-ui`). Commit nothing from `vendor/` or `swd/`, no stock disassembly or byte dumps, no values from this unit.

## Checks

- `make -C firmware check test`, the new tests included; `make -C firmware hamlib`; `~/Work/.venv/bin/python -m pytest -q` in `pmr171/`; `tools/pinmap/check.py` after the builds (it reads `build/uhsdr/fw-i40h7.elf`: keep the build folder until it has run); `~/Work/.venv/bin/python -I tools/panelsim/check.py` passes, 5/5 scenes.
- `tools/build-uhsdr.sh both` unchanged (5 and 38 warnings). `firmware-pmr171` passes the layout, EEPROM and full pin checks with no more warnings than at the merge base, each new one seen and named in the report. `firmware-pmr171-negtest` fails its pin check on all 5 cases. `firmware-pmr171-boot` passes with 4. Start builds only through `tools/build-uhsdr.sh`; if one gives up (exit 3), run it once more, then report it. Waiting for a build: one call that returns when it ends; past 10 minutes, hand back with the run's pid and log.
- Never commit build files (`.d`, `.Td`, `.o`, anything a build writes); if a build deletes a tracked file, say so and leave it.
- Run anything that can loop under `timeout`. Before handing back, list the processes in your worktree and stop yours by pid.
- Small commits, plain one-line messages, no trailers; push each, in both repositories (`git push -u origin channels-store` the first time). Docs in commits of their own.
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.
- Running record: write `docs/reports/channels-store.md` at your first commit and keep it current (items done with their commits, the warnings, a Next line), inside a command you run anyway.

## Done when

All checks pass on the final commits. Report at `docs/reports/channels-store.md` (at most 50 lines): commits in both repositories, each item with its tests, the wear figures, the stall and where erases go, the flash and RAM the image grew by, what a device run would confirm (the stock PC software writes a channel, a power cycle keeps it, the stock's channels show after the first boot, sector 14's checksum unchanged after), Next.

## After

The coordinator merges `channels-store` (fork first), then an Opus xhigh review of the store's flash writes before any image with it is flashed, then `channels-ui`.
