# swd-runner: one command per SWD test row, with its guards inside, tested without the radio

Agent: pmr171-dev, Opus high. Call budget 50, hard: keep the last 10 for the checks and the report. Written 27 Nov 2026 23:53 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force. Roadmap item 9 (`docs/roadmap.md`).

## Why

Every device run (the read-only checks the last four jobs asked for, the restore drill, the first boot) should be one runner call per test row, with its safety checks inside the same call, so a session never types `openocd` commands one by one near the radio. No device is attached now: the runner is written and tested against a stand-in, and run later with the owner's OK.

## Read only

- The device steps the earlier jobs asked for: `docs/reports/pin-map.md` § Device steps, `docs/reports/board-io.md` and `docs/reports/rf-switch.md` § What a board photo or SWD read would settle, `docs/reports/first-boot.md` (its device steps and heartbeat addresses).
- `STATUS.md` § Session handoff, the flash lesson: sectors 0, 14 and 15 are never erased or written.
- `CLAUDE.md` § This project's own rules, the Device line.
- `openocd`'s own `interface/stlink.cfg` and `target/stm32h7x.cfg` (under `/usr/share/openocd/scripts/`).

## What the code does now

- `/usr/bin/openocd` is installed. The probe is an ST-Link V2 on header `P6`; the radio is unplugged now and runs on its own battery when attached, never powered from the probe.
- The stock flash backup is `~/Work/pmr171-re/swd/dump-*/flash_2M.bin` (local only). No runner exists.

## What to change

Branch `swd-runner` from `origin/master`, worktree `~/Work/pmr171-wt/swd-runner`. This repo only.

1. `tools/swd/run.py <row> [options]` (stdlib Python, run with `python3 -I`): one row per call, a summary of at most 20 lines on stdout, the full record in `~/Work/pmr171-re/swd/runs/<UTC time>-<row>.txt` (local, never committed).
2. Guards in every row, before anything else, each failing the call with its reason: no other `openocd` running; the probe answers; target voltage in the battery's range, not the probe's 3.3 V alone (decide the bound and say why); the core and device ID are an STM32H74x/75x; the readout protection level is read and printed.
3. Read-only rows, none halting the core: `probe` (the guards only); `gpio` (MODER, AFRL, AFRH, ODR, IDR of every port, with a `--label` such as rx, tx or a key name); `stock-ram` (the expander output cache, the SPI4 table, SPI2 CFG1 and the other addresses the reports list); `heartbeat` (our boot-test words read twice a second apart, decoded: stage, counter moving, fault record); `verify-app` (sectors 1-9 read back and compared by hash with the backup, nothing written).
4. Write rows: `restore-app` (sectors 1-9 from the backup, verified) and `flash-boot-test <elf>` (only the sectors the image needs). Each refuses without `--write`, refuses any address outside sectors 1-13 before calling `openocd`, checks the backup's hash against the one recorded at its first read, and verifies after writing.
5. A stand-in `openocd` for tests (a script on `PATH` in the tests only) and `tools/swd/test_run.py`: every guard's refusal, the sector bound, `--write` required, and each row's command list. `--dry-run` prints the `openocd` commands a row would send.
6. `docs/device-runs.md`: each row, what it reads or writes, its guards, the order for the first session (`probe`, `gpio` in RX, `stock-ram`, `verify-app`, then the write rows only with the owner's OK), and the known limits (a debug read of cached RAM can lag the core).

## Leave alone

No device, no real `openocd` connection, no probe. The fork, `firmware/`, `pmr171/`. Commit nothing from `vendor/` or `swd/`. Nothing written in `~/Work/pmr171-re` except by the runner's own record path, which the tests point at a temporary folder.

## Checks

- `python3 -I -m pytest -q tools/swd` passes (pytest is installed); `make -C firmware check test` passes.
- Small commits, plain one-line messages, no trailers; push each (`git push -u origin swd-runner` the first time).
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.

## Done when

The tests pass on the final commit and `docs/device-runs.md` lists every row. Report at `docs/reports/swd-runner.md` (at most 80 lines): commits, the rows, the guards and their bounds, what can't be tested without the radio, Next.

## After

The coordinator merges `swd-runner` into `master`. The first device session waits on the owner's hours and OK.
