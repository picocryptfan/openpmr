# protect-trace: what the stock does when SWR, PA temperature, battery or the TX timer pass their limits

Agent: pmr171-dev, Opus high. Call budget 34, hard: about 8 per item for items 1 and 2, 5 each for items 3 and 4, the last 8 for the doc, the report, the commit and the process check. Items are in priority order: if calls run short, the last ones go undone. Written 29 Nov 2026 20:01 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force. Roadmap item 22 (`docs/roadmap.md`).

## Why

Roadmap 22 carries the stock's TX protection into ours: SWR with the stock's threshold setting, PA temperature, low battery and the TX timer. `firmware/meters` reads all three inputs (`docs/reports/adc-meters.md`) and nothing acts on them yet. adc-meters left the stock's SWR post-step and two per-band SWR settings untraced, and no job has found what the stock does at each limit: unkey, cut power, warn, or nothing. A building job needs that before it writes the protection.

## Read only

- `docs/reports/adc-meters.md` (§ Not traced and the SWR input), `docs/reports/settings-trace.md` (search "VSWR", "TOT"), `docs/reports/settings-trace-3.md` and `settings-trace-5.md` (search "VSWR", "ts+0x128"), `docs/reports/tx-policy.md` (where our TX check sits), `docs/stock-firmware.md` § 3 (the SET rows). `docs/findings.md` lines Meters and Settings.
- `tools/stock-ana.sh` and `tools/stockana/graph.py` headers (`STOCK_ANA_DIR` is set for you). Case and row numbers come from `stock-ana.sh cases`, never from `jt`.

## What to do

Worktree `~/Work/pmr171-wt/protect-trace`, branch `protect-trace` here (the coordinator makes it and sets the commit identity). Docs only, no builds.

1. SWR: where the stock compares the SWR reading with VSWR-THRESHOLD while keyed, how often, and what it does when it passes (unkey, step the power down and by how much, a warning on screen, a latch until the next key-up). The SWR post-step and the two per-band SWR settings adc-meters named: what each holds and where it is used.
2. PA temperature: whether the stock acts on it in TX (a cut-off or a power step, at what reading, with what hysteresis), beyond the fan rule settings-trace found.
3. Low battery: whether TX is refused or the power stepped down below some voltage, and what the screen shows.
4. The TX timer: confirm TOT-TIMER's unkey at the limit, whether a warning comes first, and whether PTT must be released before the next key-up.
5. `docs/stock-firmware.md`: the facts in our own words, each with a confidence (high, medium, low).

## Leave alone

No device, no `openocd`, no fork, no `firmware/` code, no builds. `~/Work/pmr171-re`. Commit nothing from `vendor/` or `swd/`, no stock disassembly or byte dumps (addresses, offsets, thresholds as the stock's defaults and what code does are fine), no listings in the repository, no values from this unit.

## Checks

- `make -s -C firmware check test` passes (nothing in it should change).
- Run anything that can loop under `timeout`. Before handing back, list the processes in your worktree and stop yours by pid.
- Small commits, plain one-line messages, no trailers; push each (`git push -u origin protect-trace` the first time).
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.
- Running record: write `docs/reports/protect-trace.md` at your first commit and keep it current (items done, a Next line with the exact next step). Commit it with each docs commit, never in a call of its own.

## Done when

Each item is answered with a confidence or named as not found. Report at `docs/reports/protect-trace.md` (at most 50 lines): per item what the stock does, a "Fork's change list" section (what a protection job builds, each limit as a setting or a fixed bound, and which are hardware bounds that are not settings), anything not found, Next. Hand back at most 15 lines.

## After

The coordinator merges `protect-trace` and writes the protection job's brief from its change list.
