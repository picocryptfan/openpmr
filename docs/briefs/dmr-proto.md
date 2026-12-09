# dmr-proto: the SCT3258 packet layer and call state machine, host tested (DMR job 1)

Agent: pmr171-dev, Opus high (code). Call budget 80, hard: 12 for reading, 45 for the code and tests, 23 for the checks and the report. Run times on this busy machine: `make -C firmware check test` 30-45 min (run your own test target while working, the full run once at the end, detached with a summary file, waits of at most 280 s that count in the budget). Never hand back with a run going. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop. Never guess (a hard rule since 8 Dec 2026). Written 9 Dec 2026 by the coordinator, after 11:38 UTC.

## Why
The owner, 9 Dec 2026: "get started on dmr preliminary work". `docs/dmr-design.md` (read it whole) job 1.

## Start
Worktree `/home/user/Work/pmr171-wt/dmr-proto`, branch `dmr-proto` (main from branch `dmr` 93bbdd09; the fork is untouched by this job). Read `docs/reports/dmr-1.md`, and the SCT3258 and CT3258 documents dmr-1 downloaded to `$CLAUDE_JOB_DIR/tmp/dmr-docs/` (third-party: never commit them or quote passages; describe in our own words). See how other host-tested modules are laid out (`firmware/cat/`, `firmware/oproto/`) and wired into `firmware/Makefile`.

## What to do
1. `firmware/dmr/`: packet build and parse as the design says (header, the type and length fields, parity), the field table for what DMR needs first (frequency-free fields the chip owns: colour code, time slot, call type, ids, talk group, vocoder and mode settings), reply checks, time-outs, and the call state machine (reset, boot block load, configure, idle, receive, transmit request, hang). No hardware calls: the glue later supplies read, write, reset and a clock. The boot block is passed in by the caller, never stored.
2. Host tests with made-up values for each packet kind, the parity, a bad packet, every state change and every time-out; each shown failing with its edit taken out (say which).
3. What the documents and the design don't settle (field order the stock uses, reply timing): a `not known` list in the report and a comment at the field, never a guessed value used as fact.

Leave `docs/dmr-design.md` alone (`dmr-static-2` updates it in parallel): put any design change you'd make in your report.

## Leave alone
The fork, the radio, `openocd`, the USB serial port. Calibration, EEPROM, `tools/swd/`, `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`. Scratch under `$CLAUDE_JOB_DIR/tmp/dmrp-*`. Every run through `tools/capped.sh`.

## Checks
`make -s -C firmware check test FLASH_SRC=/nonexistent`: rc 0, the new tests named with their counts. Commit and push after each step. Report `docs/reports/dmr-proto.md`, at most 25 lines: files, tests and whether each failed with its edit out, what is not known, design changes proposed, Next. Hand back at most 4 lines.
