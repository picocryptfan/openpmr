# Brief: docs-only-list (Written 2026-12-16 04:30 UTC)
Model Sonnet. Budget about 20 calls.

## Goal
Add `docs/hardware-unknowns.md`, `docs/stock-firmware.md` and `docs/work-plan.md` to the docs-only list, so a pull request that changes only docs on the list skips the merge check's builds. Agreed with the co-maintainer (16 Dec), who asked for two more things in the same pull request:
1. `docs/working.md` says docs-only files are ones "no tracked file outside *.md names". Firmware comments name hardware-unknowns.md and stock-firmware.md, so that line should say no build, test or tool reads them, and that mentions in comments are fine.
2. The same paragraph's list of docs that tools read is missing two: `docs/hardware-reference.md` (`tools/panelsim/check.py`) and `docs/protocol.md` (`pmr171/tests/test_oproto.py`). Keep both off the docs-only list, and keep naming files one by one, never `docs/*.md`.

## What to do
Find where the list lives (`tools/check-record.sh`, and `tools/doc-pr.sh` if it has its own copy: both must agree) and add the three names. Check with `grep -rn` that no build, test or tool reads the three files, and say so in the report. Edit the `docs/working.md` paragraph as above. Run any test of `check-record.sh` that exists (`tools/`); if none, run the script on a test case of each kind and record what it printed in one line each. The pull request needs a code owner's review because it changes `tools/check-record.sh`; say so in its body.

## Rules for this job
- Work only in your worktree `~/Work/pmr171-wt/docs-only-list` on branch `docs-only-list` (made from `origin/master` by `tools/wt-new.sh`). Commit identity `trashphyer <trashphyer@pm.me>` (already set). Plain one-line messages, no trailers. Push after each commit.
- Commit this brief first as `docs/briefs/docs-only-list.md` (fill in Written WHEN with `date -u`). Your report is `docs/reports/docs-only-list.md`, at most 80 lines, pushed as it grows so a cut-off loses nothing.
- At the end: `git merge origin/master` (resolve nothing you do not own; if it conflicts outside your files, stop and say so), push, and open a DRAFT pull request with `gh pr create --draft` (title in plain words, body: what it does, how it was checked, what needs the owner at the radio). Never merge, approve or mark it ready.
- No TX: never key the radio, never run anything that writes the radio. No radio runs at all in this job. Never commit anything under `vendor/` or `swd/`. The stock image may be read only through `tools/stock-ana.sh`; never read the calibration sectors, the EEPROM or TX IF values, and never commit calibration values. Public repository: no personal details.
- Reply to the coordinator in at most 15 lines: result, branch, last commit, PR number, tests in one line, what needs the owner.
