# dfu-row: device test 1 (the chip's ROM updater over USB-C) as runner rows, so it runs in one call when the owner is there

Agent: pmr171-dev, Opus high (a device row that resets the radio and may key it). Call budget 22, hard: about 5 for reading, 11 for the rows and tests, 2 for the checks, the last 4 for the report. Written 2 Dec 2026 22:46 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/dfu-row`, branch `dfu-row` (main only; the fork is not touched), from master 1aec79d. Read `docs/reports/usb-cable.md` (37 lines; item 1 and "Plan" 1). Search, don't read whole files: `tools/swd/run.py` (`run_guards`, `openocd`, `parse_reads`, `words_at`, how a row takes `--write` and `--dry-run` and writes its record, the `diag` row as a model), `tools/swd/test_run.py` and `standin_openocd.py` (how rows are tested without a radio), and `docs/device-runs.md` (Guards, Rows).

## Why

Device test 1 decides whether USB-C updates use the chip's ROM updater (DFU, `0483:df11`) or our own. CORE: device tests are scripted rows, one call per row, so the owner's time on it is minutes. Nothing here runs on the radio in this job.

## What to do

1. **Row `rom-check` (read-only, no halt, no reset):** read 2 words at `0x1FF09800` (the ROM's stack pointer and reset vector) and say whether the stack pointer is in `0x24000000`-`0x24100000` (the stock bootloader jumps to the ROM only then); read the mark word at `0x38000000`; read PA9's state: GPIOA (`0x58020000`) MODER, IDR, ODR, AFRH, with pin 9's fields decoded.
2. **Row `rom-dfu` (needs `--write`; owner there, dummy load on the antenna socket, the radio's USB-C cabled to this PC):** the guards as every row; halt; write `0x99` to `0x38000000` (RAM, never flash: the row refuses any other write address, with a host test proving it); reset and run. Then at once, with no 30 s wait (these reads are inside the ROM, not our app; the row's record and its device-runs line say so, so the owner OKs it knowingly): read PA9's registers as in item 1, and watch `/sys/bus/usb/devices/*/idVendor` and `idProduct` for `0483:df11` for up to 10 s, then record its interface strings from sysfs (the flash layout; no root, no `dfu-util`, which is not installed). Then always, whatever happened: write `0` to the mark, reset and run, and record that our app is starting (the 30 s rule then holds: the row's last line says to wait 30 s and run `diag`). If SWD can't attach while the ROM runs, the record says so and the recovery is the owner's power off and on (the RAM mark does not survive it). The whole time in the ROM as short as the steps allow, printed in the record.
3. **Tests and docs:** both rows in `test_run.py` against the stand-in (the write-address guard, the recovery step running after a failed step, the decode of PA9's fields); `--dry-run` output of each checked by eye once; lines in `docs/device-runs.md` Rows with what the owner does before (`rom-dfu`: dummy load on, cable in, the owner watching the TX light and ready to switch off) and what each answer means (`df11` seen or not; PA9 an output driven high, which may key VHF/UHF TX, or not; the stack pointer check). Point `docs/reports/usb-cable.md` Plan 1 at the rows.

## Leave alone

Every flash write and erase, the existing rows' behaviour, the serial EEPROM, the fork, `web/`, the store. No device, no SWD, no USB serial port: this job only writes and tests code. Scratch files under `$CLAUDE_JOB_DIR/tmp/dr-*`.

## Checks

`python3 tools/swd/test_run.py` (count passed), and each new row's `--dry-run`. No ARM build. Each in the foreground with a `timeout` above its length. Commit and push after each item with a plain `git push`.

## Report

`docs/reports/dfu-row.md`, at most 15 lines: each row's steps and records, the write-address guard and its test, tests with counts, the owner's steps for device test 1 in order, Next. Branch pushed. Hand back at most 4 lines.
