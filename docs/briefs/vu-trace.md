# vu-trace: the stock's V/UHF power path: does its power setting reach DAC1

Agent: pmr171-dev, Opus high. Call budget 45, hard: keep the last 10 for the checks, the report and the PR. Written 16 Dec 2026 03:47 UTC by the coordinator.

## Why
The owner (16 Dec 2026): "Go full steam on tx, tx meter, tuner". V/UHF TX is next after HF (work plan phase 3 item 5). Row 21 of the TX plan checks it on the radio, and needs a prediction to check.

## Read only
- `~/Work/pmr171-wt/tx-plan/docs/reports/tx-plan.md` (draft PR #17, read-only for you): § 1 (the V/UHF items) and § 3 job G.
- `docs/reports/tx-power-b.md` § left and `docs/reports/drive-gate.md` § 2; `docs/stock-firmware.md` on V/UHF power.

## What to do
1. From the stock's code: the V/UHF branch of `0x08045978`, what it writes for each power step, and whether the power setting reaches DAC1 (or another drive) on 2 m and 70 cm. 2. Our V/UHF drive path against it, with file:line. 3. The prediction row 21 checks: the expected DAC or drive value at the lowest step. 4. Into `docs/stock-firmware.md` and the report `docs/reports/vu-trace.md`.

## Checks (from `tools/merge-check.sh`)
- Static work: the stock analysis tools outside this repository (`tools/stock-ana.sh`, `~/Work/pmr171-re`); never copy stock bytes, listings or passages into this repository: describe in our own words, with addresses. Each answer says how sure it is (read in code / inferred / not found). No builds.

## Rules for this job
- Work only in your worktree `~/Work/pmr171-wt/vu-trace` on branch `vu-trace` (made from `origin/master` by `tools/wt-new.sh`). Commit identity `trashphyer <trashphyer@pm.me>` (already set). Plain one-line messages, no trailers. Push after each commit.
- Commit this brief first as `docs/briefs/vu-trace.md` (fill in Written WHEN with `date -u`). Your report is `docs/reports/vu-trace.md`, at most 80 lines, pushed as it grows so a cut-off loses nothing.
- At the end: `git merge origin/master` (resolve nothing you do not own; if it conflicts outside your files, stop and say so), push, and open a DRAFT pull request with `gh pr create --draft` (title in plain words, body: what it does, how it was checked, what needs the owner at the radio). Never merge, approve or mark it ready.
- No TX: never key the radio, never run anything that writes the radio. No radio runs at all in this job. Never commit anything under `vendor/` or `swd/`. The stock image may be read only through `tools/stock-ana.sh` (the stock analysis tool); never read the calibration sectors, the EEPROM or TX IF values, and never commit calibration values. Public repository: no personal details.
- Heavy builds only through `tools/build-uhsdr.sh` (one at a time on this machine; it waits its turn). Host tests through `tools/capped.sh`.
- Stock means Guohetec's firmware. What we take from the stock is checked against measurement and guarded by our own protections.
- Reply to the coordinator in at most 15 lines: result, branch, last commit, PR number, tests in one line, what needs the owner.
