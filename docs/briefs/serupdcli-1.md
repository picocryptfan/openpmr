# serupdcli-1: back up and update the radio from the command line over its own link

Agent: pmr171-dev, Opus high (a tool that rewrites the radio's firmware). Call budget 35, hard: 6 for reading, 18 for the code and tests, 7 for the checks, 4 for the report. Python only: no firmware builds. A merge check runs as you start: run only the Python tests named below, never the full suites. Written 5 Dec 2026 18:40 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

The serial update (`docs/serial-update.md`) is now whole in the firmware on this branch: the radio answers FLASH_READ, UPDATE_GET and UPDATE_BEGIN (`docs/reports/updglue.md`), and on ▶ hands over to the writer program, which re-enumerates on USB and takes the chunks (`docs/reports/fwprog.md`, `docs/reports/fwint.md`). The app's side is in `web/` (`docs/reports/webupd.md`, its fake radio in `web/test/serial-update.test.js`). Bit 28 is still unset in the app's HELLO_ACK until the device runs pass. The coordinator needs a host tool to run those device runs, and testers who prefer a terminal get one too.

## Start

Worktree `/home/user/Work/pmr171-wt/serupdcli`, branch `serupdcli` (main 4c549512). Read by grepping and reading ranges only: `pmr171/pmr171/cli.py`, `transport.py` and `oproto.py` (the update messages 0xB8-0xBF are there), how the CLI opens a session with the radio today (HELLO, control, PING keep-alive), `web/serial-update.js` or wherever webupd put the flow (the window, the resume, the reconnect after the restart), `web/fwimage.js` `checkImage`, and `pmr171/tests/`.

## What to do

1. **`pmr171 fw backup [FILE]`**: FLASH_READ of sectors 1-9 (blank ones skipped by UPDATE_GET's held bits, written as 0xFF), the file and its SHA-256 printed; refuses to overwrite a file.
2. **`pmr171 fw update FILE`**: the image checks as `checkImage`; a backup first unless `--no-backup`; UPDATE_BEGIN; "press ▶ on the radio" with the seconds left; when the writer takes over, the port goes away and comes back as the same device: reopen it by its USB ids and serial number, HELLO again, then the chunks with a window (16 on USB), resends on the ACK's next offset, UPDATE_END, wait for the restart, HELLO_ACK's release name and UPDATE_GET's hash checked. A lost link: wait and resume at the radio's next offset. Every refusal printed in plain words from its reason code. Without bit 28 it refuses, unless `--force` (for the device runs only; say so in `--help`).
3. **`pmr171 fw status`**: UPDATE_GET's state, reason, held sectors and, with `--hash N`, the SHA-256 of the first N bytes.
4. **Tests** (`pmr171/tests/test_fwupdate_cli.py`): a fake radio following the writer's rules (port the web fake's rules, or share its cases), over a fake transport that can vanish and come back: the order, the window, bad CRC and offset replies, a resume, each refusal, the backup's skipping, `--force` and bit 28.

## Leave alone

Firmware, `uhsdr/`, `web/`, `tools/swd/`, `STATUS.md`, `docs/status-archive.md`, `docs/tester-guide.md`. No device, no `openocd`, no USB serial port, no key-up. Every test runs through `tools/capped.sh`. A program that crashes once is a finding: fix the cause first, never in a loop. Stop every run you start, and check by working folder that nothing of yours is left. Scratch goes under `$CLAUDE_JOB_DIR/tmp/sc-*`, never `/tmp`.

## Checks

- `cd pmr171 && python3 -I -m pytest -q tests/test_fwupdate_cli.py tests/test_oproto.py` through `tools/capped.sh`: the counts, no failures;
- `python3 -I -m pmr171 fw --help` prints the three commands.

Commit and push after each step.

## Report

`docs/reports/serupdcli.md`, at most 20 lines: the commands with an example each, the reconnect, the fake radio, the tests with counts, the device runs as commands the coordinator can paste (backup and compare with an SWD read of sectors 1-9; update the same image over USB; a cable pulled mid-write and resumed), Next. Commit it alone. Push the branch. Hand back at most 4 lines.
