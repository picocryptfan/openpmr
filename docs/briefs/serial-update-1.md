# serial-update-1: the design for updating the radio over the app's own link, with no driver or rule

Agent: pmr171-dev, Opus xhigh (design for a path that writes the radio's flash). Call budget 30, hard: 14 for reading, 12 for the design, 4 for the report. No builds. Written 5 Dec 2026 05:35 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

The owner (5 Dec 2026): "Make it seamless for the user. Always.", "Make it easy for me as if I'm someone else who doesn't know", and of the cable update through the chip's own updater (WebUSB to the ROM DFU, 0483:df11): "I don't want to connect that way anymore". Today that path needs a udev rule on Linux and a WinUSB driver on Windows. The app's normal link (USB CDC serial, and Bluetooth SPP) needs neither. The owner's later plan: the app lists firmware versions from our GitHub releases, offers to back up the user's own copy, and also offers old stock versions, fetched from the maker's own downloads.

## Start

Worktree `/home/user/Work/pmr171-wt/serial-update`, branch `serial-update` (main a946cc15, fork 4e1701e7). Read by grepping and reading ranges only: `web/dfu.js` (the checks and the write order: sectors 1-9, the vector table last, everything read back), `web/dfu-flow.js`, `docs/protocol.md` (the frame, the max payload, the commands that need control), `firmware/oproto/`, `uhsdr/mchf-eclipse/drivers/pmr171/pmr171_oproto_glue.c` and `pmr171_fwupdate_glue.c` (how the jump to the ROM updater works now), the flash guard and `firmware/` flash code (what may be erased and written), `docs/reports/usb-update.md` and `docs/reports/usb-stick.md` (what the stock bootloader in sector 0 does at start-up, and when it falls back to the stick).

## What to do

Write `docs/serial-update.md`, at most 120 lines: a design the coordinator can brief as code jobs.
1. **The path**: the radio receives the image over the open protocol and writes sectors 1-9 itself. The code that erases and writes runs from RAM (ITCM or AXI SRAM), because it rewrites the flash it normally runs from. Cover how it gets there and starts, how it talks USB while the app's code is gone, and how it ends: reset into the new image.
2. **Safety**: never sector 0, 10-15, the option bytes or the EEPROM. Every chunk checked (CRC), every sector read back, the vector table written last, and the whole image checked before the reset. A key-up refused throughout. The battery guard.
3. **Failure**: a lost link, a power cut, or a bad chunk at each stage, and what the user sees and does next in each case. The stick and the ST-Link stay as ways back. Answer from the code and docs: does the stock bootloader start the stick update when the app area is blank or half written?
4. **The protocol**: the new messages and their fields (begin with size and SHA-256, chunk, end, verify, the progress replies), the rates over USB and over Bluetooth, and how long a full image takes on each.
5. **The app's side**: how it fits `dfu-flow.js`'s steps (backup over the same link, then write), and the release list later.
6. **Jobs**: the code jobs in order, each with its tests (host tests of the RAM writer against a fake flash, the protocol in `web/test/`, panelsim for the radio's update screen), and the device runs it needs (ST-Link restore ready).

Say what is read from code and what is a guess.

## Leave alone

All code: this job writes the design only. `web/` (unless the brief says), the store's format, `tools/swd/`, the expander's band select and the clocks. Sectors 0, 14 and 15, the option bytes and the serial EEPROM: never erased or written, and the flash guard's checks must still pass. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md`, `docs/status-archive.md` or `docs/tester-guide.md`. Every test, simulator and runner goes through `tools/capped.sh`. A program that crashes once is a finding: never run it in a loop. Stop every run you start; never hand back with one going. Scratch goes under `$CLAUDE_JOB_DIR/tmp/su-*`, never `/tmp`.

## Report

`docs/reports/serial-update.md`, at most 12 lines: the design's place, the main choices, the open questions, Next. Commit the design and the report separately. Push the branch. Hand back at most 4 lines.
