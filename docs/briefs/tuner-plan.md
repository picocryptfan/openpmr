# tuner-plan: the tuner against the stock, every behaviour and setting, and the jobs to finish it

Agent: pmr171-dev, Opus xhigh. Call budget 70, hard: keep the last 10 for the report and the PR. Written 16 Dec 2026 03:21 UTC by the coordinator.

## Why
The owner (16 Dec 2026): "Go full steam on tx, tx meter, tuner". The owner's rule for the tuner: "We do what stock did. For all tuner preferences and settings." Many tuner jobs ran (`docs/reports/` tuner*, tuner-switch-*, tuner-start-*, tuner-glue-*, tune-limits, tune-line, swr-ui, swr-sweep, setup-trace-5). This job writes one current picture and the jobs to finish it. TX power and the meter are a separate job (`tx-plan`).

## Read only
- `STATUS.md` § Pick up here (lines 31-45) and § Waiting on me: the tuner items (the 8 Dec answers: the radio's own tuner, a tuner on/off switch as a button press with an on/off icon, the lowest SWR trip 2).
- `docs/work-plan.md` § Phase 3 item 4.
- `docs/stock-firmware.md`: the tuner sections (search "tuner", "ATU", "tune").
- `docs/findings.md`: the tuner lines (the SWR trim gate, `ts+0x143`).
- The newest report of each tuner series: tuner-4, tuner-switch-4, tuner-start-2, tuner-glue-2, tune-limits, tune-line, swr-ui, swr-sweep, setup-trace-5 (summary and Next sections).
- Code only to settle a claim: the tuner glue and driver files those reports name.

## What to write
`docs/reports/tuner-plan.md`, at most 80 lines:
1. A parity table: every stock tuner behaviour and setting (on/off, auto tune, tune carrier power and time, the relay sets per band, memory of a match, bypass, what the stock does on a bad SWR, the screen icon, the SWR trim gate) against ours: same / different / missing / not known, with evidence (stock-firmware.md section, report, our file:line).
2. The owner's testing list for the tuner: numbered radio rows, lowest power, 40 m first, through the ATU into the antenna, nothing outside the ham bands; rows already in STATUS Waiting on me marked with their date.
3. Jobs agents can run now without the radio, best first: name, goal, files, model, size in calls, as brief outlines.
4. Anything unknown about the tuner hardware that `docs/hardware-unknowns.md` lacks, as rows to add (write them in the report; add them to that file in the same PR).
No code changes in this job.

## Rules for this job
- Work only in your worktree `~/Work/pmr171-wt/tuner-plan` on branch `tuner-plan` (made from `origin/master` by `tools/wt-new.sh`). Commit identity `trashphyer <trashphyer@pm.me>` (already set). Plain one-line messages, no trailers. Push after each commit.
- Commit this brief first as `docs/briefs/tuner-plan.md` (fill in Written WHEN with `date -u`). Your report is `docs/reports/tuner-plan.md`, at most 80 lines, pushed as it grows so a cut-off loses nothing.
- At the end: `git merge origin/master` (resolve nothing you do not own; if it conflicts outside your files, stop and say so), push, and open a DRAFT pull request with `gh pr create --draft` (title in plain words, body: what it does, how it was checked, what needs the owner at the radio). Never merge, approve or mark it ready.
- No TX: never key the radio, never run anything that writes the radio. No radio runs at all in this job. Never read or commit anything under `vendor/` or `swd/` dumps, calibration values, EEPROM or TX IF numbers. Public repository: no personal details.
- Heavy builds only through `tools/build-uhsdr.sh` (one at a time on this machine; it waits its turn). Host tests through `tools/capped.sh`.
- Stock means Guohetec's firmware. What we take from the stock is checked against measurement and guarded by our own protections.
- Reply to the coordinator in at most 15 lines: result, branch, last commit, PR number, tests in one line, what needs the owner.
