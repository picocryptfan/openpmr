# fwwriter-1: the serial update's writer core, host-tested against a fake flash

Agent: pmr171-dev, Opus high (the code that will rewrite the radio's firmware). Call budget 40, hard: 6 for reading, 22 for the code and its tests, 8 for the checks, 4 for the report. `make check test` takes 5-15 min: run it detached and wait in calls of at most 280 s. No firmware builds. Written 5 Dec 2026 06:00 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

The design is `docs/serial-update.md` (read §1-§4 and §6 job 1 in full; it is 84 lines). The owner (5 Dec 2026): "Make it seamless for the user. Always." This is job 1 of 6: portable C only, no registers. Another job (updproto) is adding messages 0xB8-0xBF to `firmware/oproto` and the docs at the same time: don't touch `firmware/oproto`, `docs/protocol.md` or `web/`; use the design's §4 field lists and state and reason codes exactly, so the two meet.

## Start

Worktree `/home/user/Work/pmr171-wt/fwwriter`, branch `fwwriter` (main 9a71e914; the fork at `uhsdr/`, branch `fwwriter`, 4e1701e7). Read by grepping and reading ranges only: `firmware/chanstore/` and its test's fake flash (`test_flash_store.c` or wherever the Makefile's `FLASH_T` points), `uhsdr/mchf-eclipse/misc/v_eprom/pmr171_flash_guard.h` and its host test, `web/dfu.js` `checkImage` (the image checks to match), and how `firmware/Makefile` adds a module's test to `test` and `check`.

## What to do

1. **`firmware/fwwriter/`**: the state machine of §1-§3 behind a small flash interface (erase sector, program 32-byte word, read) and a clock, so the fork's program (a later job) supplies the registers. BEGIN with its checks (size, padding, stack pointer and reset vector as `checkImage` does, model and variant with 0xFF as not stated); the erase list (sector 1 first, then up to the image's end, then any later non-blank sector of 1-9); chunks in order only, CRC-32 checked before writing, written by words, read back before the ACK; the first chunk held in RAM; SHA-256 over the rest plus the held chunk; then the held chunk's other words, word 0 last; the whole image hashed again from flash; a mismatch erases sector 1 again. Resume after a link drop at the next offset; a new BEGIN starts again; the retry limits of §3. SHA-256 and CRC-32 of your own, small, with the standard test vectors.
2. **The update guard**: erase and program only inside 0x08020000-0x0813FFFF (sectors 1-9), checked inside the module before every flash call, so no caller can get round it. Keep the store's guard as it is.
3. **Host tests** (`firmware/tests` or the module's folder, wired into `make test` and `check`): the fake flash from §6 job 1 (two banks of 128 KB sectors, words written once and erased to 0xFF, injected erase, program and read-back failures); a whole write; a power cut at every step (word 0 blank until the very last write, so the bootloader's check fails); a link drop and resume at every chunk; bad CRC, wrong offset, the retry limits; refusal of sectors 0 and 10-15, of an image past sector 9, of a bad stack pointer or reset vector, of a model mismatch; a SHA-256 mismatch at the end leaves word 0 blank. Give the counts.

The battery floor and whether a Bluetooth link may resume are questions for the owner: make each a parameter of the module, defaulting to the safer choice (no resume from a link other than the one that began; a floor parameter the app job sets), and say so in the report.

## Leave alone

`firmware/oproto`, `docs/protocol.md`, `web/`, `uhsdr/` except the guard's test if you must touch it, the store and its format, `tools/swd/`. Sectors 0 and 10-15, the option bytes and the serial EEPROM: never erased or written by anything this job adds, and the flash guard's checks must still pass. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md`, `docs/status-archive.md` or `docs/tester-guide.md`. Every test, simulator and runner goes through `tools/capped.sh`. A program that crashes once is a finding: fix the cause before running it again, never in a loop. Stop every run and every waiter you start; never hand back with one going. Scratch goes under `$CLAUDE_JOB_DIR/tmp/fw-*`, never `/tmp`.

## Checks

- `make -s -C firmware check test` through `tools/capped.sh`: rc 0, with the new test's counts and the names of any failing.

Commit and push after each step.

## Report

`docs/reports/fwwriter.md`, at most 20 lines: the module's interface, the code size (`size` on the host object is enough as a guide), the tests and their counts, the defaults chosen for the owner's questions, what the fork's program must supply, Next. Commit it alone. Push the branch. Hand back at most 4 lines.
