# fwprog-1: the serial update's writer program, run from the TCMs

Agent: pmr171-dev, Opus high (the program that rewrites the radio's firmware). Call budget 50, hard: 8 for reading, 28 for the program and its build, 10 for the checks, 4 for the report. Each build 3-6 min (one at a time, on a lock): run it detached and wait in calls of at most 280 s. A merge check is running as you start: before any build, simulator or test run, wait until `pgrep -f tools/merge-check.sh` prints nothing, in calls of at most 280 s (they count in the budget). Written 5 Dec 2026 06:20 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

The owner (5 Dec 2026): "Make it seamless for the user. Always." The design is `docs/serial-update.md` (read all of it; §1 and §2 are this job). Job 1 is merged into this branch: `firmware/fwwriter/` (the state machine, the guard `fw_guard_*`, SHA-256, CRC-32; read `docs/reports/fwwriter.md` and `fwwriter.h`). Job 2's codec is in `firmware/oproto` (0xB8-0xBF, `docs/reports/updproto.md`). Another job (updglue) is writing the app's side at the same time (FLASH_READ, UPDATE_GET, UPDATE_BEGIN's checks and the confirm); it calls one hook, `Pmr171Update_Handoff(const fw_handoff_t*)`, that this job supplies.

## Start

Worktree `/home/user/Work/pmr171-wt/fwprog`, branch `fwprog` in both repositories (main bd0c2f99, fork 16b13988). Read by grepping and reading ranges only: the fork's linker script `arm-gcc-link_h7_pmr171.ld` and how `.bank2_ro` is placed, `tools/build-uhsdr.sh` and the fork's Makefile rules for the pmr171 targets, `tools/check-pmr171-layout.sh`, the USB device set-up (`usbd_conf.c`, `usbd_desc.c`, the CDC and composite descriptors), the Bluetooth module's UART in `docs/hardware-reference.md` and its glue, the display's SPI2 pins (ST7789V, CS PD7, D/C PI8), and the bootloader's reboot mark (`docs/reports/usb-update.md`).

## What to do

1. **`fw_handoff_t`** in a shared header under `firmware/fwwriter/` (magic, version, the link, size, SHA-256, first 32 bytes, chunk size, model, variant, battery reading, the descriptors' place if they are handed over), at a fixed DTCM address. Commit it first and push, so updglue can use it.
2. **The writer program**: its own link for ITCM (code, vectors) and DTCM (data, stack, buffers), carried in the image as a read-only blob in sectors 8-9, copied and started by `Pmr171Update_Handoff` in the order §1 gives (interrupts and DMA off, USB stopped and the pull-up dropped, D-cache cleaned and off, the copy, the block, the jump). In the writer: `fw_ops_t` on the flash registers (SER/SNB per sector, bank 2's 0-1 for 8-9, cleared after each; never OPTKEYR), the IWDG kicked in the poll loop and around each erase, both links by polling (USB with the app's descriptors byte for byte; the module's UART), frames mapped to the `fw_*` calls, UPDATE_STATE on `changed`, a progress bar and one status line on the display, a fault handler that shows the error and waits, and at the end the reboot mark and a system reset. ST's PCD and USBD code compiled into the blob and polled from the loop is fine if it fits; say what you chose and why.
3. **The layout check** gains: the blob's sections only in ITCM and DTCM, no undefined symbols, no flash-control writes outside `fw_flash_*`, no blob in the `--no-flash-writes` image, and the image still inside sectors 1-9 with bank 1 free reported.
4. **Tests**: a host build of the writer's frame dispatch against fake links and the fake flash, if it can share `test_fwwriter`'s model; the firmware-pmr171 build. Bit 28 stays unset in HELLO_ACK: the coordinator sets it after the device runs.

## Leave alone

`web/`, the app's glue that updglue is writing (`pmr171_oproto_glue.c`'s handlers, the confirm page), `firmware/fwwriter/fwwriter.c`'s rules (fix a bug there only with a test that shows it), the store and its format, `tools/swd/`. Sectors 0 and 10-15, the option bytes and the serial EEPROM: never erased or written by anything this job adds, and the flash guard's checks must still pass. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md`, `docs/status-archive.md` or `docs/tester-guide.md`. Every test, simulator and runner goes through `tools/capped.sh`. A program that crashes once is a finding: fix the cause before running it again, never in a loop. Stop every run and every waiter you start; never hand back with one going. Don't change the release name, TX Lock's default or the TX range's default. Scratch goes under `$CLAUDE_JOB_DIR/tmp/fp-*`, never `/tmp`.

## Checks

- `make -s -C firmware build/test_fwwriter` and any new test, run by name through `tools/capped.sh`;
- `tools/build-uhsdr.sh firmware-pmr171`: warnings 37 (or say each new one), bool order 0 failing, flash guard passing; `tools/check-pmr171-layout.sh` on its ELF with the new checks passing, and the blob's size.

Commit and push after each step, in both repositories where both change.

## Report

`docs/reports/fwprog.md`, at most 20 lines: the blob's build and link, its size in ITCM and DTCM, the handoff order, the USB choice, the checks with results, the device runs it needs, Next. Commit it alone. Push both repositories. Hand back at most 4 lines.
