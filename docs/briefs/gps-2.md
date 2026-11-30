# gps-2: the GPS job's fork side: the port, settings, clock, the radio's 0x99 and the web panel

Agent: pmr171-dev, Opus high (a new serial port, pins and a link type on the radio). Call budget 45, hard: about 4 for reading, 26 for code and tests, 7 for builds, the last 8 for docs and the report. Items are in priority order: if calls run short, the last ones go undone. Written 30 Nov 2026 12:35 UTC by the coordinator. Building lane, both repositories.

## Why

`gps` (`docs/reports/gps.md` on branch `gps`) built `firmware/gps` and the 0x99 codecs, then ran out of calls before the fork. This job finishes `docs/briefs/gps.md` items 2 to 5 on the same branches.

## Read only

- `docs/briefs/gps.md` (the whole task, its Leave alone and Checks hold here too) and `docs/reports/gps.md` (30 lines; its § Next gives each hook's file and line).
- Only the fork files the Next names, open by function.

## What to do

Same worktree and branches: `~/Work/pmr171-wt/gps` on `gps` (at `4240b29`), the fork at its `uhsdr/` on `gps` (at `ab611ebb`, nothing of yours yet). Don't rebase or merge master in: the coordinator merges.

1. `docs/briefs/gps.md` item 2, the port glue, and the PA3 answer.
2. Item 3, the settings, ids 541-543, and the read-only line.
3. Item 5's radio side: 0x99 sent on stream 6 as `gps` designed it (a SUBSCRIBE sends one at once; rate 0 is one and stop), capability bit 16 set in HELLO_ACK.
4. Item 4, the clock.
5. The web GPS panel (fix, grid, UTC, satellites; position only when the user opens it), with a test on the pure part.
6. Bring `docs/reports/gps.md` up to date (at most 50 lines): every item, the ids and defaults, the warnings, what a device run would confirm, Next.

## Checks

As `docs/briefs/gps.md` § Checks: the host suites, then `firmware-pmr171` and `firmware-pmr171-rx` one at a time behind the lock, warnings at `tools/warnings-baseline` or each new one named.

## Done when

Branch `gps` is pushed in both repositories with the checks passing. Hand back at most 10 lines.
