# stock-meter: how the stock computes its shown watts and SWR

Agent: pmr171-dev, Opus high. Call budget 45, hard: keep the last 10 for the checks, the report and the PR. Written 16 Dec 2026 03:32 UTC by the coordinator.

## Why
The owner (16 Dec 2026): "Go full steam on tx, tx meter, tuner". Radio rows 5-9 of the TX plan set our meter's scale against the owner's meter; they need a law to check, and the stock's own meter is that law.

## Read only
- `~/Work/pmr171-wt/tx-plan/docs/reports/tx-plan.md` (draft PR #17, read-only for you): § 1 (the open items this job touches) and § 3, job B. Its paths: `g/` is `uhsdr/mchf-eclipse/drivers/pmr171/`, `fw/` is `firmware/`.
- `docs/stock-firmware.md`: the meter and power sections. `docs/reports/tx-meter.md` (summary and Next).

## What to do
1. Where the stock's power bar reads from, and the formula from the ADC reading to the shown watts (does it apply 16 x 30 / 34 or another factor, per band?). 2. Why Aram's RAM forward-power and SWR values stayed 0.01 and 1.0 while keyed on the stock. 3. The stock's reflected and SWR rule. 4. Write them into `docs/stock-firmware.md` and the report `docs/reports/stock-meter.md`, with the law rows 5-9 should check.

## Checks (from `tools/merge-check.sh`)
- Static work: the stock analysis tools outside this repository (`tools/stock-ana.sh`, `~/Work/pmr171-re`); never copy stock bytes, listings or passages into this repository: describe in our own words, with addresses, in `docs/stock-firmware.md` and the report. Each answer says how sure it is (read in code / inferred / not found). No builds needed.

## Rules for this job
- Work only in your worktree `~/Work/pmr171-wt/stock-meter` on branch `stock-meter` (made from `origin/master` by `tools/wt-new.sh`). Commit identity `trashphyer <trashphyer@pm.me>` (already set). Plain one-line messages, no trailers. Push after each commit.
- Commit this brief first as `docs/briefs/stock-meter.md` (fill in Written WHEN with `date -u`). Your report is `docs/reports/stock-meter.md`, at most 80 lines, pushed as it grows so a cut-off loses nothing.
- At the end: `git merge origin/master` (resolve nothing you do not own; if it conflicts outside your files, stop and say so), push, and open a DRAFT pull request with `gh pr create --draft` (title in plain words, body: what it does, how it was checked, what needs the owner at the radio). Never merge, approve or mark it ready.
- No TX: never key the radio, never run anything that writes the radio. No radio runs at all in this job. Never read or commit anything under `vendor/` or `swd/` dumps, calibration values, EEPROM or TX IF numbers. Public repository: no personal details.
- Heavy builds only through `tools/build-uhsdr.sh` (one at a time on this machine; it waits its turn). Host tests through `tools/capped.sh`.
- Stock means Guohetec's firmware. What we take from the stock is checked against measurement and guarded by our own protections.
- Reply to the coordinator in at most 15 lines: result, branch, last commit, PR number, tests in one line, what needs the owner.

