# coverage-refresh: bring the coverage table's status column up to date

Agent: pmr171-dev, Sonnet (docs only). Call budget 25, hard: about 15 for reading, the last 10 for the edits and the commit. Written 30 Nov 2026 13:35 UTC by the coordinator.

## Why

`docs/coverage.md` is the owner's measure of done ("all the ham radio protocols, features, and needs are fulfilled by this radio and a phone or laptop, without the need of any other software"). Its status column was written 29 Nov 2026 and hasn't kept up: rows read "not planned" though they have a roadmap number, and work merged since (GPS and grid squares, APRS receive, FT8 send, the decoders, the settings link, channels) isn't shown.

## Read only

- `docs/coverage.md` (89 lines), `docs/roadmap.md` by item number (search, don't read it all), the `## ` headings and first lines of the reports in `docs/reports/` that a row's status depends on (search by name: `ls docs/reports`, `grep -l`), `git log --oneline master | grep Merge | head -60` for what's merged.

## What to do

Worktree `~/Work/pmr171-wt/coverage-refresh`, branch `coverage-refresh` here from local `master` (the coordinator makes it and sets the identity). No fork worktree.

1. Each row's status says one of: `done on the radio` (merged, device-tested), `built, untested on the radio` (merged, host-tested only: name the report), `in progress` (a branch or brief), `planned` (a roadmap item), `not planned` (no roadmap item). Keep `stock` and `UHSDR` where they say what the stock firmware or UHSDR already has. Short words; a report link where it helps.
2. A row with a roadmap number never reads "not planned".
3. Under the table's lead paragraph, one line with the counts by status, dated.
4. Change nothing else in the doc: no rows added or removed, no other columns, the owner's words untouched. If a row looks wrong in another column, list it in the report instead.
5. Report `docs/reports/coverage-refresh.md`, at most 25 lines: the counts before and after, rows whose status you couldn't settle and why, rows that look wrong elsewhere.

## Leave alone

No code, no builds, no device. Other docs. `send-fixes` is running in code: nothing it touches is yours.

## Done when

Branch `coverage-refresh` is pushed with the two files changed, in small commits, plain one-line messages, no trailers. Hand back at most 6 lines.
