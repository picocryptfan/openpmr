# pa-safety: keeping the PA from overheating or over-driving, and a safe way to find the real power limit

Agent: pmr171-dev, Opus xhigh. Call budget 60, hard: keep the last 10 for the checks, the report and the PR. Written 16 Dec 2026 03:51 UTC by the coordinator.

## Why
The owner (16 Dec 2026): "we need some way to make sure we aren't overheating or over driving the pa, and figure out the real limit of the power of this radio without damaging it." At power step 25 the owner measured 14-27 W on FM and 4-22 W on CW across 160-10 m (`docs/reports/power-run-16dec.md`); 80 m FM gave 27 W, above the stock's 20 W top range.

## Read only
- `docs/reports/power-run-16dec.md` (whole; it is short).
- `docs/reports/pa-study.md` (the datasheet limits, the parts not yet confirmed), `docs/reports/tx-current.md`, `docs/reports/adc-meters.md`, `docs/reports/tx-protect.md`, `docs/reports/tx-plan.md` (§ 1), `docs/reports/stock-meter.md` if merged, else `~/Work/pmr171-wt/stock-meter/docs/reports/stock-meter.md` (the stock's over-power cut `0x080483c0`).
- `docs/hardware-unknowns.md`: the PA rows (49-53).
- Code only to settle a claim: the protection and meter glue the reports name.

## What to do
`docs/reports/pa-safety.md`, at most 80 lines:
1. What protects the PA today: each trip (SWR, PA temperature, supply, timer, watt limit, the stock's over-power cut if we copy it) with its threshold, its reading and file:line, and whether it has been seen acting on the radio.
2. What is missing against overheating and over-driving: for example a per-band drive cap from a measured table, a temperature derating, a duty-cycle limit for long key-ups and digital modes, a supply-current limit if the radio can sense it (say whether it can, from the hardware docs). Each with what it needs (a reading we have, or a hardware unknown).
3. A safe procedure to find the real power limit with the owner at the radio: the order (lowest steps first, one band at a time), what is read at each step (the owner's meter, our forward and reflected, PA temperature, supply voltage and current if readable), the stop rules (a temperature, a current, a dissipation estimate from the datasheet, any rise in SWR), and the cool-down between steps. Nothing outside the ham bands. Mark everything that depends on unconfirmed parts.
4. The jobs to build it, best first, as brief outlines (model, size). The power meter's scale comes first (the owner: fix the meter so the steps can be measured, then drop the useless steps): say how the meter job and the step job fit in.
No code changes in this job.

## Checks (from `tools/merge-check.sh`)
- Docs only: none.

## Rules for this job
- Work only in your worktree `~/Work/pmr171-wt/pa-safety` on branch `pa-safety` (made from `origin/master` by `tools/wt-new.sh`). Commit identity `trashphyer <trashphyer@pm.me>` (already set). Plain one-line messages, no trailers. Push after each commit.
- Commit this brief first as `docs/briefs/pa-safety.md` (fill in Written WHEN with `date -u`). Your report is `docs/reports/pa-safety.md`, at most 80 lines, pushed as it grows so a cut-off loses nothing.
- At the end: `git merge origin/master` (resolve nothing you do not own; if it conflicts outside your files, stop and say so), push, and open a DRAFT pull request with `gh pr create --draft` (title in plain words, body: what it does, how it was checked, what needs the owner at the radio). Never merge, approve or mark it ready.
- No TX: never key the radio, never run anything that writes the radio. No radio runs at all in this job. Never commit anything under `vendor/` or `swd/`. The stock image may be read only through `tools/stock-ana.sh` (the stock analysis tool); never read the calibration sectors, the EEPROM or TX IF values, and never commit calibration values. Public repository: no personal details.
- Heavy builds only through `tools/build-uhsdr.sh` (one at a time on this machine; it waits its turn). Host tests through `tools/capped.sh`.
- Stock means Guohetec's firmware. What we take from the stock is checked against measurement and guarded by our own protections.
- Reply to the coordinator in at most 15 lines: result, branch, last commit, PR number, tests in one line, what needs the owner.
