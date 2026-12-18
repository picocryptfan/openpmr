# tx-docs: the stale TX claims in our docs, corrected

Agent: pmr171-dev, Sonnet. Call budget 20, hard: keep the last 10 for the checks, the report and the PR. Written 16 Dec 2026 03:32 UTC by the coordinator.

## Why
The owner (16 Dec 2026): "Go full steam on tx, tx meter, tuner". The TX plan found claims in our docs that the code no longer shows; wrong docs send the next job the wrong way.

## Read only
- `~/Work/pmr171-wt/tx-plan/docs/reports/tx-plan.md` (draft PR #17, read-only for you): § 1 (the open items this job touches) and § 3, job H. Its paths: `g/` is `uhsdr/mchf-eclipse/drivers/pmr171/`, `fw/` is `firmware/`.
- The plan's § 4 and the doc files it names.

## What to do
1. Correct each claim in § 4 in the doc that makes it, with the file:line that shows the truth, in plain words. 2. Change no code. 3. Report `docs/reports/tx-docs.md` (a few lines).

## Checks (from `tools/merge-check.sh`)
- Docs only: none.

## Rules for this job
- Work only in your worktree `~/Work/pmr171-wt/tx-docs` on branch `tx-docs` (made from `origin/master` by `tools/wt-new.sh`). Commit identity `trashphyer <trashphyer@pm.me>` (already set). Plain one-line messages, no trailers. Push after each commit.
- Commit this brief first as `docs/briefs/tx-docs.md` (fill in Written WHEN with `date -u`). Your report is `docs/reports/tx-docs.md`, at most 80 lines, pushed as it grows so a cut-off loses nothing.
- At the end: `git merge origin/master` (resolve nothing you do not own; if it conflicts outside your files, stop and say so), push, and open a DRAFT pull request with `gh pr create --draft` (title in plain words, body: what it does, how it was checked, what needs the owner at the radio). Never merge, approve or mark it ready.
- No TX: never key the radio, never run anything that writes the radio. No radio runs at all in this job. Never read or commit anything under `vendor/` or `swd/` dumps, calibration values, EEPROM or TX IF numbers. Public repository: no personal details.
- Heavy builds only through `tools/build-uhsdr.sh` (one at a time on this machine; it waits its turn). Host tests through `tools/capped.sh`.
- Stock means Guohetec's firmware. What we take from the stock is checked against measurement and guarded by our own protections.
- Reply to the coordinator in at most 15 lines: result, branch, last commit, PR number, tests in one line, what needs the owner.

