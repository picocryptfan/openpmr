# tx-rows: one scripted runner call per TX radio row, ready for the owner

Agent: pmr171-dev, Opus high. Call budget 60, hard: keep the last 10 for the checks, the report and the PR. Written 16 Dec 2026 03:47 UTC by the coordinator.

## Why
The owner (16 Dec 2026): "Go full steam on tx, tx meter, tuner". When the owner says "ready for tests", each TX row must run as one call: the owner tells, we key once at the lowest power, everything is read and saved. Today many rows are prose.

## Read only
- `~/Work/pmr171-wt/tx-plan/docs/reports/tx-plan.md` (draft PR #17, read-only for you): § 2 (the 21 rows) and § 3 job D.
- `tools/swd/run.py` (its existing rows, guards and `diag`), `docs/device-runs.md`, `tools/swd/test_run.py`.

## What to do
1. One `tools/swd/run.py` row per § 2 row that SWD can serve, each one call: the guards inside the same command (the app window focus and no call active where a phone is involved, the lowest power step read back before any key-up, nothing outside the ham bands, a refusal when any guard fails), `diag` and the expander reads before and after, written to a file per row under `build/tx-rows/`. A key-up row never keys by itself: it waits for the owner's key-up or prints the exact key-up step for the coordinator, who keys only with the owner's OK.
2. Tests in `tools/swd/test_run.py` with the stand-in OpenOCD for every new row, including each guard refusing.
3. The rows in `docs/device-runs.md`, each with what it settles.
4. Report `docs/reports/tx-rows.md`.

## Checks (from `tools/merge-check.sh`)
- `tools/capped.sh python3 -I -m pytest -q -o tmp_path_retention_policy=failed tools/swd`.

## Rules for this job
- Work only in your worktree `~/Work/pmr171-wt/tx-rows` on branch `tx-rows` (made from `origin/master` by `tools/wt-new.sh`). Commit identity `trashphyer <trashphyer@pm.me>` (already set). Plain one-line messages, no trailers. Push after each commit.
- Commit this brief first as `docs/briefs/tx-rows.md` (fill in Written WHEN with `date -u`). Your report is `docs/reports/tx-rows.md`, at most 80 lines, pushed as it grows so a cut-off loses nothing.
- At the end: `git merge origin/master` (resolve nothing you do not own; if it conflicts outside your files, stop and say so), push, and open a DRAFT pull request with `gh pr create --draft` (title in plain words, body: what it does, how it was checked, what needs the owner at the radio). Never merge, approve or mark it ready.
- No TX: never key the radio, never run anything that writes the radio. No radio runs at all in this job. Never commit anything under `vendor/` or `swd/`. The stock image may be read only through `tools/stock-ana.sh` (the stock analysis tool); never read the calibration sectors, the EEPROM or TX IF values, and never commit calibration values. Public repository: no personal details.
- Heavy builds only through `tools/build-uhsdr.sh` (one at a time on this machine; it waits its turn). Host tests through `tools/capped.sh`.
- Stock means Guohetec's firmware. What we take from the stock is checked against measurement and guarded by our own protections.
- Reply to the coordinator in at most 15 lines: result, branch, last commit, PR number, tests in one line, what needs the owner.
