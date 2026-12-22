# tuner-stock-search: the stock's tuner search and its 5 % accept margin as the default, ours kept as a choice

Agent: pmr171-dev, Opus high. Call budget 60, hard: keep the last 10 for the checks, the report and the PR. Written 16 Dec 2026 03:50 UTC by the coordinator.

## Why
The owner's rule for the tuner: "We do what stock did." On 16 Dec 2026 the owner said yes to the stock's search as the default, with ours as a choice.

## Read only
- `~/Work/pmr171-wt/tuner-plan/docs/reports/tuner-plan.md` (draft PR #16, read-only for you): § 1 (the search rows) and § 3 job 3.
- `~/Work/pmr171-wt/tuner-stock-read/docs/reports/tuner-stock-read.md` (draft PR #22, read-only for you): the stock's search (`0x0805d5f4`, the 20 relays through `0x0805cd58`) and the trim it writes.
- `docs/stock-firmware.md`: the tuner bullet. `firmware/tuner/` and `test_tuner`; SF:51's rule as the plan names it.

## What to do
1. The stock's search order and stop rule (short: stops at the first reading under the VSWR-TUNER setting, with its 5 % accept margin) as the default in `firmware/tuner/`; ours (longer, aiming at 1.20) kept as a settings choice, defaulting to the stock's. Where the stock's search is not clear from the docs, say so and copy only what is clear.
2. Do NOT copy the stock's failed-tune trim (the owner said no on 16 Dec). Matches stay kept across power-off (the owner said yes). The tune runs at the lowest power step (the owner said yes).
3. Host tests in `test_tuner` on both sides: SWR sequences where the stock stops early and where it searches on, every relay set it may pick, the margin's edge, and the choice switching between the two searches.
4. The new setting in the settings tables, the app and `development/hidden-settings.md` if hidden; report `docs/reports/tuner-stock-search.md`.

## Checks (from `tools/merge-check.sh`)
- `tools/capped.sh make -s -C firmware check test` (host tests).
- If code under `uhsdr/` changes: `tools/build-uhsdr.sh firmware-pmr171` (heavy, one at a time; run detached, `setsid -w nohup tools/build-uhsdr.sh firmware-pmr171 > build/tuner-stock-search-build.log 2>&1 &`, wait with `timeout 280 tail --pid=<pid> -f /dev/null` calls) and `tools/capped.sh python3 -I -m pytest -q -p no:cacheprovider tools/txtick`.
- Search each file you change across the build files and check scripts (the panel simulator, the web app and its tests included), and run any harness that includes it.

## Rules for this job
- Work only in your worktree `~/Work/pmr171-wt/tuner-stock-search` on branch `tuner-stock-search` (made from `origin/master` by `tools/wt-new.sh`). Commit identity `trashphyer <trashphyer@pm.me>` (already set). Plain one-line messages, no trailers. Push after each commit.
- Commit this brief first as `docs/briefs/tuner-stock-search.md` (fill in Written WHEN with `date -u`). Your report is `docs/reports/tuner-stock-search.md`, at most 80 lines, pushed as it grows so a cut-off loses nothing.
- At the end: `git merge origin/master` (resolve nothing you do not own; if it conflicts outside your files, stop and say so), push, and open a DRAFT pull request with `gh pr create --draft` (title in plain words, body: what it does, how it was checked, what needs the owner at the radio). Never merge, approve or mark it ready.
- No TX: never key the radio, never run anything that writes the radio. No radio runs at all in this job. Never commit anything under `vendor/` or `swd/`. The stock image may be read only through `tools/stock-ana.sh` (the stock analysis tool); never read the calibration sectors, the EEPROM or TX IF values, and never commit calibration values. Public repository: no personal details.
- Heavy builds only through `tools/build-uhsdr.sh` (one at a time on this machine; it waits its turn). Host tests through `tools/capped.sh`.
- Stock means Guohetec's firmware. What we take from the stock is checked against measurement and guarded by our own protections.
- Reply to the coordinator in at most 15 lines: result, branch, last commit, PR number, tests in one line, what needs the owner.
