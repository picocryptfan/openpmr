# usb-cable: firmware updates over the USB-C cable from the web app, how it can work

Agent: pmr171-dev, Opus high (design touching the bootloader and the flash). Call budget 24, hard: about 14 for reading and working it out, the last 6 for the report, the rest spare. Written 2 Dec 2026 22:22 UTC by the coordinator. Design only: no code in the fork, no build, no device. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/usb-cable`, branch `usb-cable` (main; the fork only read). Read `docs/reports/usb-update.md` (61 lines: the stock bootloader, its RAM words, the stick update). Search `docs/hardware-reference.md` (USB, line 188 on; clocks), the fork's bootloader source (`uhsdr/mchf-eclipse/src/bootloader/`) and its ROM-bootloader jump, the web app (`web/`) for how it talks to the radio. Don't read whole files.

## Why

The owner, 2 Dec 2026: "And when will we be able to flash it via USB?" `docs/coverage.md`, security: "firmware update with rollback". The project's aim is the radio plus a phone or laptop with no other software, so an update from the web app over the USB-C cable is the target. The stick route (USB-A, `FW-NEW.bin`) exists and gets its first device test separately.

## What to do

1. **Can the chip's own USB updater run here?** The stock bootloader jumps to the ROM bootloader when `0x38000000` holds `0x99`: confirm from the code what it sets up first. The STM32H7's ROM USB DFU on OTG_FS (PA11/PA12, the USB-C port): what it needs (the HSE crystal and its frequency, VBUS sensing, pin state, anything the stock bootloader leaves set), and whether anything on this board stops it. Known against guessed, each marked; the one device test that settles it.
2. **Design:** how our firmware enters update mode (a SET row and a protocol command from the web app, with a confirm on the radio; the RAM word and a reset), how the web app flashes over WebUSB DFU (DfuSe) in Chrome on a laptop and on Android (iPhones have no WebUSB: say what they get), writing only sectors 1-9, the image checked as `tools/make-update.py` does, a read-back verify, what a cut cable or a flat battery leaves and how to recover (the stick, SWD). The ROM updater can write anything, sector 0, 14 and 15 included: weigh the web app's own address guard against the flash's write protection in the option bytes (and the risk of changing option bytes), and recommend.
3. **Rollback:** what "update with rollback" can mean here (the previous image kept where, the space it needs, or the stock file on a stick), and the simplest that works.
4. **Libraries:** any WebUSB DFU code the web app could use, with its licence (GPLv3-compatible or not), or what writing our own takes.
5. **Plan:** the jobs in order with rough sizes, and the device tests with what each needs from the owner.

## Leave alone

Everything is read only: the fork, `tools/swd/`, the web app, the store. No device, no USB serial port. Scratch files under `$CLAUDE_JOB_DIR/tmp/uc-*`. Other jobs work on the keys, the Modes list and the spectrum.

## Report

`docs/reports/usb-cable.md`, at most 40 lines: items 1-5, each fact marked known or guess with its source (file and line, or the ST document and section), Next. Commit and push it with a plain `git push`. Hand back at most 4 lines.
