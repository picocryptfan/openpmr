# updproto-1: the serial update's messages in the protocol, the codecs and their tests

Agent: pmr171-dev, Opus high (the protocol that will carry the radio's firmware). Call budget 35, hard: 6 for reading, 18 for the docs, codecs and tests, 7 for the checks, 4 for the report. `make check test` takes 5-15 min, `node --test web/test/` about 15 s. Run the long one detached and wait in calls of at most 280 s. No firmware builds. Written 5 Dec 2026 06:00 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

The design is `docs/serial-update.md` (read §4 in full and §1-§2 for the meaning; it is 84 lines). This is job 2 of 6. Another job (fwwriter) is writing the writer's state machine in `firmware/fwwriter/` at the same time: don't touch it; use the design's §4 field lists and state and reason codes exactly, so the two meet.

## Start

Worktree `/home/user/Work/pmr171-wt/updproto`, branch `updproto` (main 9a71e914; the fork at `uhsdr/`, branch `updproto`, 4e1701e7). Read by grepping and reading ranges only: `docs/protocol.md` (the version, the capability bits, how FW_UPDATE 0xB6/0xB7 is written up, the max payload), `firmware/oproto/` (the codec, the type table, `vectors.json`), `pmr171/oproto.py`, the web codec under `web/` and its tests in `web/test/`.

## What to do

1. **`docs/protocol.md`**: version 1.5, capability bit 28 (serial update), and the eight messages 0xB8-0xBF exactly as §4 gives them: fields, sizes, byte order, which need control, the state and reason codes, the rules (chunks in order, the chunk size a multiple of 32 from 32 to 992, FLASH_READ inside sectors 1-9 only, else ERROR 3). Keep 0xB6/0xB7 and say they stay for the ROM path for now.
2. **The codecs**: encode and decode for each new message in `firmware/oproto` (C), `pmr171/oproto.py` and the web codec, with length checks that refuse short or long payloads. Add test vectors to `vectors.json` for each message, including the edge cases (a 992-byte chunk, the last padded chunk, an empty UPDATE_END, UPDATE_GET with and without its size), so all three codecs are tested against the same bytes.
3. **Nothing answers yet**: the radio's glue keeps answering these types as it does unknown ones today, and bit 28 stays unset in HELLO_ACK until the writer exists. Say where the glue will hook in later.

## Leave alone

`firmware/fwwriter/`, `web/dfu*.js`, the app's pages, `uhsdr/`, the store and its format, `tools/swd/`. Sectors 0 and 10-15, the option bytes and the serial EEPROM: never erased or written by anything this job adds, and the flash guard's checks must still pass. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md`, `docs/status-archive.md` or `docs/tester-guide.md`. Every test, simulator and runner goes through `tools/capped.sh`. A program that crashes once is a finding: fix the cause before running it again, never in a loop. Stop every run and every waiter you start; never hand back with one going. Scratch goes under `$CLAUDE_JOB_DIR/tmp/up-*`, never `/tmp`.

## Checks

- `make -s -C firmware check test` through `tools/capped.sh`: rc 0, with the names of any failing;
- `node --test web/test/` through `tools/capped.sh`: rc 0, with the count;
- the Python codec's tests (find how they run), with the count.

Commit and push after each step.

## Report

`docs/reports/updproto.md`, at most 20 lines: the messages added, the vectors, the tests in each language with counts, where the glue hooks in later, Next. Commit it alone. Push the branch. Hand back at most 4 lines.
