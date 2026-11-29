# protect-trace-4: does a held PTT key again after the stock's TX timer, and what sets the per-band trims

Agent: pmr171-dev, Opus high. Call budget 10, hard: about 4 per item, the last 2 for the doc, the report, the commit and the process check. Items are in priority order: if calls run short, the last ones go undone. Written 29 Nov 2026 20:33 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force. `docs/reports/protect-trace-3.md` § 3 and Next.

## Why

protect-trace-3 found where the stock's TX timer unkeys and the flag the keying path reads, but not whether a PTT still held keys the radio again; tx-protect assumes it doesn't, until released. It also found the per-band SWR and forward power trim ids, whose forward defaults read power at 0.4 x until calibrated, but not the screen that sets them or which band each id is. Those trims are per-unit calibration our EEPROM import will need.

## Read only

- `docs/reports/protect-trace-3.md` (whole, 24 lines), `docs/reports/eeprom-import.md` (how ids are named and which were left open).
- `tools/stock-ana.sh` and `tools/stockana/graph.py` headers (`STOCK_ANA_DIR` is set for you). Case and row numbers from `stock-ana.sh cases`, never from `jt`.

## What to do

Worktree `~/Work/pmr171-wt/protect-trace-4`, branch `protect-trace-4` here (the coordinator makes it and sets the commit identity). Docs only, no builds.

1. The keying path past `0x08047908`: after the timer clears `0x240799f5`, does a PTT held down key the radio again on the next pass, only after release, or never until something else; and is there a warning (`0x08072c02`)?
2. The screen or routine that writes ids 45-55, 496-498, 499-509 and 527-531 (the setup screens eeprom-import left open), and which band each id is.
3. `docs/stock-firmware.md`: the facts in our own words with confidences.

## Leave alone

No device, no `openocd`, no fork, no `firmware/` code, no builds. `~/Work/pmr171-re`. Commit nothing from `vendor/` or `swd/`, no stock disassembly or byte dumps, no listings in the repository, no values from this unit (the stock's ids, defaults and ranges are fine).

## Checks

- `make -s -C firmware check test 2>&1 | tail -3` passes (nothing in it should change).
- Run anything that can loop under `timeout`. Before handing back, list the processes in your worktree and stop yours by pid.
- Small commits, plain one-line messages, no trailers; push each (`git push -u origin protect-trace-4` the first time).
- Running record: write `docs/reports/protect-trace-4.md` at your first commit and keep it current. Commit it with each docs commit, never in a call of its own.

## Done when

Each item is answered with a confidence or named as not found. Report at `docs/reports/protect-trace-4.md` (at most 25 lines): per item what the stock does, where tx-protect differs, the bands per id as a short list, Next. Hand back at most 10 lines.

## After

The coordinator merges `protect-trace-4`, carries any timer change to the next building job that touches tx-protect, and the trim ids to the EEPROM import's next job.
