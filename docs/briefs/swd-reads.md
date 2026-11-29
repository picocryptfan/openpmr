# swd-reads: every SWD read the reports ask for, in runner rows, and the first session as one checklist

Agent: pmr171-dev, Opus high. Call budget 40, hard: about 12 to collect the reads, 15 for the rows and their tests, 5 for the checklist, the last 8 for the checks and the report. Written 29 Nov 2026 16:56 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force. Roadmap items 4 and 5 (`docs/roadmap.md`).

## Why

Most open questions now end in "an SWD read would confirm it": key levels held, the encoder's direction, the SPI4 PLL words, the BK4819's state, expander 4 at 70, 145, 435 and 1296 MHz, the A/B setting byte, the SAI2 and DMA registers, the TX-side pins. They are spread over about 20 reports. The owner hasn't set device hours yet; when they do, the first session should read all of them with the radio in each state once, from a checklist, each read a runner row (`docs/device-runs.md`: one row per call, read-only rows never halt the core).

## Read only

- `docs/device-runs.md` (all of it: rows, guards, the first session's order).
- `tools/swd/run.py`, `tools/swd/test_run.py`, `tools/swd/standin_openocd.py`: open by function.
- Every SWD read asked for: `grep -n -i 'swd' docs/reports/*.md docs/hardware-reference.md docs/pin-map.md`, then only those lines and their lists. `STATUS.md` § Waiting on me item 1.

## What to change

Worktree `~/Work/pmr171-wt/swd-reads`, branch `swd-reads` here; the fork is not changed (the coordinator makes the worktree and sets the commit identity).

1. A table in the report: every read asked for, with the report that asks, the address or register, the radio's state for it (stock firmware; a frequency, a mode, a key held, the A/B setting, RX or TX), and what it settles. Merge duplicates; drop any already covered by a row, saying which. TX-state reads are listed but marked for a later session with the dummy load (Waiting on me item 5).
2. `tools/swd/run.py`: rows for the receive-state reads, read-only, no halt, `mdw`/`mdb` only, as the existing read rows are; a state the owner sets by hand is a `--label` the record's name keeps, and the row prints what to set before it reads. Tests in `test_run.py` against the stand-in: each new row's commands, its decoded summary, and a refusal of any write or halt command reaching a read row.
3. `docs/device-runs.md` § Order for the first session: one checklist in the order that needs the fewest changes of the radio's state (power on, tune here, hold this key, switch A/B), each step the row to run and what it settles, with a rough time per step. Write rows stay as now, each needing the owner's OK.

## Leave alone

No device, no `openocd` run, no flashing. The guards and the write rows' refusals (read them, don't loosen them). `firmware/`, the fork, `pmr171/`, `tools/panelsim/`. Commit nothing from `vendor/` or `swd/`, no stock disassembly or byte dumps, no values from this unit.

## Checks

- `~/Work/.venv/bin/python -I -m pytest -q tools/swd/test_run.py`, the new tests included; every row's `--dry-run` prints its commands and exits 0.
- `make -C firmware check test` unchanged.
- Small commits, plain one-line messages, no trailers; push each (`git push -u origin swd-reads` the first time).
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.
- Running record: write `docs/reports/swd-reads.md` at your first commit and keep it current (the table, items done with their commits, a Next line with the exact next step); commit it docs-only and push it in the same command as each commit, inside a command you run anyway, never a call of its own. A usage limit can stop you without warning, and the next job carries on from your last push.

## Done when

All checks pass on the final commit. Report at `docs/reports/swd-reads.md` (at most 70 lines): commits, the reads table, the new rows, the checklist's length and rough time, Next.

## After

The coordinator merges `swd-reads`, then the next item in `STATUS.md` § Pick up here.
