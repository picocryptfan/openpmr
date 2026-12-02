# coverage-refresh: the coverage table's status column brought up to date

Agent: pmr171-dev, Sonnet (docs). Call budget 18, hard: about 9 for reading, 5 for the edit, the last 4 for the report. Written 2 Dec 2026 02:00 UTC by the coordinator. Docs only: no code, no builds, no device calls.

## Why

`docs/coverage.md` is the owner's measure of done ("all the ham radio protocols, features, and needs are fulfilled by this radio and a phone or laptop"). Its status column and its counts line date from 30 Nov 2026; much has been built since (the web app's log with ADIF, FT8 and JS8 sending, APRS, the MODE key, settings over the link). Some rows say "planned" for work that is built.

## Start

Worktree `/home/user/Work/pmr171-wt/coverage-refresh`, branch `coverage-refresh` (from master).

## What to do

1. For each row not "not planned": find its evidence in `docs/findings.md` (one line per job), `docs/reports/` (by name and `grep`, never whole files) and `docs/device-runs.md` (device records). Set the status to one of the table's own words, with the report it rests on:
   - "done on the radio" only where a device record shows it working on our image on the radio;
   - "built, untested on the radio" where host tests or the web app's tests cover it;
   - "in progress" where a job built part of it (say which part in a few words);
   - "planned" otherwise.
2. Rewrite the counts line with today's date and the new counts.
3. Change nothing else: rows, routes and wording stay; no legal commentary; your own words.

## Leave alone

Every file but `docs/coverage.md` and your report. Commit nothing from `vendor/` or `swd/`.

## Report

`docs/reports/coverage-refresh.md`, at most 25 lines: the old and new counts, each row that changed (one line: row, old, new, evidence), anything you could not settle. Branch `coverage-refresh` pushed. Hand back at most 4 lines.
