# tuner-stock-read: what the stock's tuner does where we don't know, read from the stock's code

Agent: pmr171-dev, Opus high. Call budget 45, hard: keep the last 8 for the report and the PR. Written 2026-12-16 03:32 UTC by the coordinator.

## Why
The owner's rule for the tuner: "We do what stock did. For all tuner preferences and settings." The tuner plan (`~/Work/pmr171-wt/tuner-plan/docs/reports/tuner-plan.md`, draft PR #16, read-only for you) lists what is still not known about the stock's tuner. This job settles it from the stock's code, so the next tuner jobs copy the stock and not a guess.

## Read only
- The tuner plan above: § 1 (the parity table, its "not known" rows) and § 3 job 1.
- `docs/stock-firmware.md`: the tuner bullet. `docs/hardware-unknowns.md`: row 76 and the tuner rows.
- The stock analysis tools and notes the stock-firmware doc names (the disassembly lives outside this repository in `~/Work/pmr171-re`; never copy stock bytes, listings or passages into this repository: describe in our own words, with addresses).

## What to find
1. The stock's tune step at `0x0805d7f0` and `0x0805d81e` against the collaborator's command 0x21 (row 76): what each does, in order.
2. What reads the per-band matches on a band change: does a band change restore the band's stored match, and when.
3. Whether the tuner's on/off flag is saved across power-off, and where.
4. Where a failed tune's trim goes and what reads it.
Each answer with its addresses and how sure it is (read in code / inferred / not found). Write them into `docs/stock-firmware.md`'s tuner bullet and close or update the matching `docs/hardware-unknowns.md` rows. Report `docs/reports/tuner-stock-read.md`.

## Rules for this job
- Work only in your worktree `~/Work/pmr171-wt/tuner-stock-read` on branch `tuner-stock-read` (made from `origin/master` by `tools/wt-new.sh`). Commit identity `trashphyer <trashphyer@pm.me>` (already set). Plain one-line messages, no trailers. Push after each commit.
- Commit this brief first as `docs/briefs/tuner-stock-read.md` (fill in Written WHEN with `date -u`). Your report is `docs/reports/tuner-stock-read.md`, at most 80 lines, pushed as it grows so a cut-off loses nothing.
- At the end: `git merge origin/master` (resolve nothing you do not own; if it conflicts outside your files, stop and say so), push, and open a DRAFT pull request with `gh pr create --draft` (title in plain words, body: what it does, how it was checked, what needs the owner at the radio). Never merge, approve or mark it ready.
- No TX: never key the radio, never run anything that writes the radio. No radio runs at all in this job. Never read or commit anything under `vendor/` or `swd/` dumps, calibration values, EEPROM or TX IF numbers. Public repository: no personal details.
- Heavy builds only through `tools/build-uhsdr.sh` (one at a time on this machine; it waits its turn). Host tests through `tools/capped.sh`.
- Stock means Guohetec's firmware. What we take from the stock is checked against measurement and guarded by our own protections.
- Reply to the coordinator in at most 15 lines: result, branch, last commit, PR number, tests in one line, what needs the owner.

