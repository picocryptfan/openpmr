# watch-row: one runner row that logs chosen words while the owner acts (key holds, encoders, Bluetooth checks)

Agent: pmr171-dev, Opus high (runner code that reads the radio). Call budget 30, hard: about 6 for reading, 16 for code and tests, the last 8 for docs and the report. Written 30 Nov 2026 03:45 UTC by the coordinator. Trace lane slot; master only, no fork.

## Why

- `keys none` failed at 03:28 UTC 30 Nov (`~/Work/pmr171-re/swd/runs/20261130T032807Z-keys-none.txt`: "the reads 0.5 s apart differ"): some word changes with no key held, so the one-key-per-call row can't run, and 22 holds at one call each would cost 22 calls and the owner's time.
- The owner sees only the coordinator's messages, never the runner's output. The coordinator sends the order of actions first, starts the row detached, and the owner acts in that order. The row must already be polling when they start.
- `bt-modes` (`docs/reports/bt-modes.md` § 5, device checks 1-5) needs the same kind of reads while the owner pairs a phone and opens MUSIC.

## Read only

- `tools/swd/run.py`: the `keys`, `encoder` and `save-poll` rows (save-poll's TCL loop with a cap and openocd's clock is the pattern), `check_ops`, the guards. Search, don't read the whole file. Its tests and `tools/swd/standin_openocd.py`.
- `docs/reports/bt-modes.md` § 5; `docs/device-runs.md`, the keys, encoder and save-poll entries.

## What to do

1. A row `watch --set keys|encoder|bt`, read only, never halting the core (as save-poll: no `halt`, `reset` or register reads; `check_ops` holds it to that). Each set is a named list of words: `keys` the `keys` row's words (the key map, EXTI pending, the GPIO input words it reads); `encoder` the `encoder` row's; `bt` the bytes at `0x2405D7FA` (module set up), `0x2405D404` (bit 6, Bluetooth audio), `0x2405D942` (model index), the words at `0x24000B20` and `0x24000B28` (expanders), and the USART1 buffer at `0x30007420` (64 bytes).
2. One openocd session, a TCL loop with a cap (default 120 s, `--cap`, at most 600): a baseline of `--settle` seconds (default 5) with nothing touched, then polling as fast as the link allows. Each pass that differs from the last is logged with openocd's clock, to the record only.
3. Bits that change during the baseline are marked noisy and left out of events (the summary names them). An event is a set of bits leaving their baseline level and coming back, with start and end times. `keys` and `encoder` print the events in order (bits and length), so the coordinator matches event k to the k-th action sent; `encoder` also prints the counter's net change per event. `--events N` ends the run after N events.
4. Privacy: the `bt` set prints only which tokens appeared in the buffer and when (`QV`, `BAUD`, `NAMA`, `MICVL`, `OK`, `CONNECTED`, `DISCONNECT`, and any other upper-case word the module sends, at most 12 letters), with byte counts. Never raw bytes, names, PINs or anything shaped like a MAC address on stdout or in the record. The raw buffer goes to its own file next to the record (`<record>-bt-raw.bin` in `~/Work/pmr171-re/swd/runs/`, never committed), so a grep of the record can't pull it.
5. Exits: 0 ran to the cap or to `--events`; 2 refused (guard); 3 the link dropped mid-run (the log so far is kept and summarised); 4 no event seen.
6. Tests on the stand-in: a bit toggling in the baseline is left out; two holds read as two events in order; an encoder count; the token filter never printing a MAC-shaped string or a name; `check_ops` refusing a halt in this row; the cap; exit 3. The existing tests still pass.
7. Docs, in their own commit: the row in `docs/device-runs.md` with the owner's steps for each set (hold each key about 2 s with 2 s between; each knob a few steps one way, a pause, the same back; the phone steps from bt-modes check 3), in place of the one-key-per-call steps.
8. Report `docs/reports/watch-row.md` (at most 40 lines): what the row does, its exits, the poll rate expected (a guess until a device run), what the stand-in can't test, and the commit the tests ran on.

## Leave alone

No device calls: no `openocd`, no runner commands against the probe. No other row changes, except a line in the `keys` row's failure text pointing to `watch --set keys`.

## Checks

On your final commit: `~/Work/.venv/bin/python -m pytest -q tools/swd`, the `pmr171` pytest, and `run.py watch --help` with no probe.

## Done when

The row, tests and docs are pushed on branch `watch-row` (worktree `~/Work/pmr171-wt/watch-row` from `origin/master`) with the checks passing. Hand back at most 12 lines.

## After

The coordinator merges, then runs `watch --set keys` with the owner holding the 22 keys in the order sent, then `encoder`, then `bt` with the owner's phone.
