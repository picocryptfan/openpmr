# watch-row-2: events the keys runs can trust

Agent: pmr171-dev, Opus high (runner code that reads the radio). Call budget 24, hard: about 4 for reading, 14 for code and tests, the last 6 for docs and the report. Written 30 Nov 2026 04:15 UTC by the coordinator. Trace lane; master only, no fork.

## Why

The three `watch --set keys` runs of 30 Nov 2026 (`~/Work/pmr171-re/swd/runs/20261130T035626Z-watch-keys.txt`, `...T035837Z...`, `...T040139Z...`) read most keys, but showed three faults:

- Run 1 ended early at `--events 22`: one-pass blips (0.0 s) counted as events.
- Run 2 read as one long event: a bit that changed and stayed changed (a key pressed in the baseline, or a setting the stock flipped) held the event open, so every later key joined it.
- The record logs only about the first 16 s when noisy bits change every pass (`WATCH_KEEP` 4000 passes at about 244 a second), so a long run can't be re-read from its record.

## Read only

- `tools/swd/run.py`: the `watch` row (`WATCH_WORDS`, `WATCH_GAP_MS`, `WATCH_KEEP`, `KEY_NAMES`, the event code), its tests and `tools/swd/standin_openocd.py`. Search, don't read the whole file.
- The three records above, for the shapes of the blips and the stuck bit (no values of anything but the watched words).

## What to do

1. For `keys`, an event is a change in the key map word (`KEY_NAMES` bits) lasting at least `--min-ms` (default 100); the GPIO and EXTI bits only annotate it. Shorter changes are listed as blips in the summary and never count toward `--events`. `encoder` keeps its counter rule with the same minimum.
2. A bit that stays changed for more than `--stuck-s` (default 5) is moved to a new baseline at that point (the summary names it and the time), so it no longer holds an event open.
3. The record logs only passes that differ from the last in bits that aren't noisy, plus one pass every second; no `WATCH_KEEP` cut for those. The count of passes left out is in the summary.
4. Tests on the stand-in: a 1-pass blip not counted; a stuck bit re-baselined and the next two taps read as two events; 60 s of noisy bits with taps at 50 s still logged; the existing watch tests pass.
5. Docs, in their own commit: `docs/device-runs.md` Known limits loses the line on these faults; the keys steps keep taps, never holds.
6. Report `docs/reports/watch-row-2.md` (at most 30 lines): the rules, the defaults and the commit the tests ran on.

## Leave alone

No device calls. No other row changes. The `bt` set's privacy rules stay as they are.

## Checks

On your final commit: `~/Work/.venv/bin/python -m pytest -q tools/swd`, the `pmr171` pytest, `run.py watch --help` with no probe.

## Done when

Pushed on branch `watch-row-2` (worktree `~/Work/pmr171-wt/watch-row-2` from `origin/master`) with the checks passing. Hand back at most 10 lines.
