# usb-update: the stock bootloader's USB stick update traced, and an update file made from our image

Agent: pmr171-dev, Opus high. Call budget 50, hard: keep the last 8 for the checks and the report. Written 29 Nov 2026 15:17 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force. Roadmap item 29 (`docs/roadmap.md`).

## Why

The owner and other users will install our firmware, and go back to stock, with a USB stick through the stock bootloader (`FW-NEW.bin` on the stick, hold Power), not over SWD. We know only that the bootloader checks the app's stack pointer before jumping. We don't know what it erases: the stock app is about 1.37 MB, so a stock update reaches into sectors 10-11, where our config store lives, and sector 14 holds the stock's channels and sector 15 an older copy. Nor do we know whether it looks for the stick on every boot (a broken app could then always be replaced by stick) or only when the app asks. Both settle whether the stick is a safe way in and a safe way back.

## Read only

- `docs/stock-firmware.md` § 6 and gaps 3 and 7; `docs/hardware-reference.md`: search "Flash map", "USB-A"; `docs/reports/bsp-flash.md` § Final memory map.
- `tools/build-uhsdr.sh` (what it builds and where the `.bin` lands); `tools/check-pmr171-layout.sh` for the style of a build-output check.
- Stock bootloader: `STOCK_ANA_PART=boot tools/stock-ana.sh CMDS` (sector 0 of the SWD backup, linked at `0x08000000`; the header says how). Start from the stack check at `0x0800268c` and its callers `0x08002b3c` and `0x08002af4`, the strings (`str BOOTLOADER`, `str FW-NEW`, `str Flash`), and the flash controller's registers (`const` on `0x52002000`, the FLASH base).
- Stock app, only to find whether it asks the bootloader for an update: `tools/stock-ana.sh` (the app part).

## What to change

Worktree `~/Work/pmr171-wt/usb-update`, branch `usb-update` here; the fork is not changed (the coordinator makes the worktree and sets the commit identity).

1. From the bootloader, with evidence and confidence per fact ("unknown" is an answer):
   - what starts an update: the stick checked on every boot, or only with a key held, or a flag the app leaves (RAM, backup register, a flash word); what happens with no stick, an empty stick, a stick over 8 GB;
   - the file: how the stick and FAT are read, the name rule, what is checked in the file (size, header, CRC, the vector table), the largest size accepted;
   - the flash: which sectors are erased and in what order (by the file's size or a fixed range), whether sectors 0 and 10-15 are ever touched, how the last partial flash word (32 bytes) is written, any read-back, what happens on a failure part way (and so whether the stick can still recover the unit after it);
   - after 100%: what it waits for, and why leaving the stick in reflashes;
   - the error codes and their meaning, in our own words.
2. `tools/make-update.sh` (or Python): makes `build/uhsdr/FW-NEW.bin` from `fw-i40h7-pmr171.bin`, padded as item 1 requires, and refuses an image that fails the bootloader's checks (the stack pointer range, the reset vector inside the image) or that would reach a sector item 1 says the update must not touch, or past our app's sectors 1-9. A host test on made-up images: good, bad stack pointer, too big, odd length.
3. A draft `docs/install.md` for users: installing our firmware by stick and going back to stock (the stock's own `FW-NEW.bin`), with what each way keeps and loses (settings, channels, calibration), from item 1 only. Mark every step not yet tried on a radio.
4. `docs/stock-firmware.md` (§ 6, gap 7) and `docs/hardware-reference.md` (the flash map): the facts, in our own words.

## Leave alone

No device, no `openocd`, no flashing, no writing a stick. The fork, the flash guard and the config store. `pmr171/`, `tools/panelsim/`. Commit nothing from `vendor/` or `swd/`, no stock disassembly or byte dumps, and no `FW-NEW.bin` or other build output.

## Checks

- The new host test passes; `tools/build-uhsdr.sh firmware-pmr171` then the new tool on its `.bin`, both clean (start builds only through `tools/build-uhsdr.sh`; if one gives up with exit 3, run it once more, then report it).
- `make -C firmware check test`; `~/Work/.venv/bin/python -I tools/panelsim/check.py` passes, 5/5 scenes.
- Small commits, plain one-line messages, no trailers; push each (`git push -u origin usb-update` the first time).
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.
- Running record: write `docs/reports/usb-update.md` at your first commit and keep it current (findings with evidence and confidence, items done with their commits, a Next line with the exact next step); commit it docs-only and push it in the same command as each commit, and at least every 10 calls while tracing, inside a command you run anyway, never a call of its own.

## Done when

All checks pass on the final commit. Report at `docs/reports/usb-update.md` (at most 60 lines): commits, what starts an update, what is erased, whether the stick can always recover the unit, the tool and its refusals, what a device run would confirm, Next.

## After

The coordinator merges `usb-update`, then the next item in `STATUS.md` § Pick up here.
