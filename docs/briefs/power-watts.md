# power-watts: power set in watts per band, a working watt limit and a PA temperature limit setting

Agent: pmr171-dev, Opus xhigh. Call budget 60, hard: keep the last 10 for the checks, the report and the PR. Written 2026-12-16 04:10 UTC by the coordinator.

## Why
The owner (16 Dec 2026): "We need to fix the power meter so we can properly measure the power steps. So we can get rid of the useless ones." And: "We should also have a temp shutoff setting that like the swr and watt limit setting. I think watt limit is also broken, it would be nice if pa step was variable based on band watt output, and known safe pa temp. Or whatever you think the best way to achieve that. Because the users will still want to be able to set the specific power output in watts, not neccisaraly the step." The owner said yes to the cool-down and SWR stop rules in the PA safety report. The owner's supply shows no current, only its voltage drop; the radio has a 5 A blade fuse in its supply lead. 80 m is to be held to about 20 W until photos show the PA's transistors (job `cap-80m`, running now: build on its table, don't redo it).

## Read only
- `docs/reports/pa-safety.md` if merged, else `~/Work/pmr171-wt/pa-safety/docs/reports/pa-safety.md` (draft PR #28, read-only for you) (whole, 70 lines).
- `~/Work/pmr171-wt/meter-users/docs/reports/meter-users.md` (draft PR #30, read-only for you) (the meter readers, the watt limit on 14.12 x F, what is not known about the scale).
- `docs/reports/power-run-16dec.md` (FM and CW watts at step 25 on every band).
- `docs/reports/tx-plan.md` § 1 and § 2 (rows 5-10: the meter scale).
- The settings rows for the SWR trip, the watt limit and the PA temperature, and the code that acts on them (find them from the reports' file:line).

## What to do
`docs/reports/power-watts.md`, at most 80 lines, the design the build jobs follow:
1. Power in watts: how the user sets watts per band (or one figure for all bands), how the firmware turns watts into drive on each band and mode (a per-band step-to-watts table measured on the radio, interpolated; where it lives: the unit's own settings store, never the repository; a model-keyed default table per `CLAUDE.md`'s rule for other models), what shows until a band is measured, and how the useless steps (less than about 0.3 dB over the step below) drop out.
2. The watt limit: why it doesn't work today, and how it works on real watts once the meter is scaled; the order of work (the meter scale rows first).
3. A PA temperature limit setting beside the SWR and watt limits: what it does at the limit (cut back to a lower power, or unkey), its default and range with the basis for each figure (the stock's 70 C, our 71/64 refusal, the NTC's unknown place: say plainly which figures are choices), hysteresis, and a derating from watts and temperature if the heat run supports one.
4. Over-current with no current reading: what the supply's voltage drop under key can tell (the radio reads its supply voltage), and a stop rule that keeps the radio's draw well under its 5 A fuse.
5. The jobs to build it, best first, as brief outlines (model, size), each with its host tests and the radio rows that check it.
Docs only; no code in this job.

## Checks (from `tools/merge-check.sh`)
- Docs only: none.

## Rules for this job
- Work only in your worktree `~/Work/pmr171-wt/power-watts` on branch `power-watts` (made from `origin/master` by `tools/wt-new.sh`). Commit identity `trashphyer <trashphyer@pm.me>` (already set). Plain one-line messages, no trailers. Push after each commit.
- Commit this brief first as `docs/briefs/power-watts.md` (fill in Written WHEN with `date -u`). Your report is `docs/reports/power-watts.md`, at most 80 lines, pushed as it grows so a cut-off loses nothing.
- At the end: `git merge origin/master` (resolve nothing you do not own; if it conflicts outside your files, stop and say so), push, and open a DRAFT pull request with `gh pr create --draft` (title in plain words, body: what it does, how it was checked, what needs the owner at the radio). Never merge, approve or mark it ready.
- No TX: never key the radio, never run anything that writes the radio. No radio runs at all in this job. Never commit anything under `vendor/` or `swd/`. The stock image may be read only through `tools/stock-ana.sh` (the stock analysis tool); never read the calibration sectors, the EEPROM or TX IF values, and never commit calibration values. Public repository: no personal details.
- Heavy builds only through `tools/build-uhsdr.sh` (one at a time on this machine; it waits its turn). Host tests through `tools/capped.sh` and under the build lock, one heavy job at a time on this machine (`flock -w 1500 "${XDG_RUNTIME_DIR:-/tmp}/pmr171-build.lock" tools/capped.sh make -s -C firmware check test`), never beside a build in the same worktree, and run detached (`setsid -w nohup ... > build/<job>-tests.log 2>&1 &`) and waited on with `timeout 280 tail --pid=<pid> -f /dev/null` calls: their run time is not known and can pass 280 s.
- Stock means Guohetec's firmware. What we take from the stock is checked against measurement and guarded by our own protections.
- Reply to the coordinator in at most 15 lines: result, branch, last commit, PR number, tests in one line, what needs the owner.
