# Brief: pwr-table (Written 2026-12-16 04:31 UTC)
Model Opus, effort high. Budget about 50 calls.

## Goal
The per-unit power table, `docs/reports/power-watts.md` §1 and §5 job 5 (on branch `origin/power-watts`, read with `git show`; its last section has the owner's answers): a new module `firmware/pwrtab/` that, for a set figure in watts and a drive band slot, gives the drive step to use. The UI and the drive hookup are a later job (`pwr-watts`): not this one.

## What to build
1. The table: per slot of the drive's band index that holds a row (`eepromcal_hfp_row_ids`), up to 6 measured points (step, forward watts), one u16 each (step in bits 15-11, 0.1 W in bits 10-0), stored in the unit's settings store, never in the repository. Store ids from 880 up, as many as the design needs (`EEPROM_FIRST_UNUSED` past them); 877 and 878 are taken by other branches. If master has taken any of yours by the time you merge, stop and say so.
2. Between two measured points, the step is interpolated on √P, giving a fractional step; the factor is interpolated between the whole steps' factors from `eepromcal_hfp_factor`, so each board variant's table rule works.
3. A slot's top by the 0.3 dB rule (the first of two steps in a row under 7.2 % over the step below ends it); a table not rising is refused.
4. The owner's answers: Q1 yes, a set figure a slot can't reach gives the slot's top and its watts, for a "14 W MAX" display; Q2 yes, a slot not yet measured gives a step the user picks, marked not measured; Q3 yes, the figure is peak power on SSB, and on AM the carrier is a quarter of it. Give these as results of the module's API; the display is `pwr-watts`'s.
5. Link rows to write and read a slot's points, following how the link writes other settings, so the app can enter the owner's measured rows later.
6. Model-specific figures in tables keyed by model id and board variant, never hard-coded to the PMR-171.

## Tests
Host tests on each rule and every slot (interpolation, the top rule, a falling table refused, out of range, not measured, the store round trip), each failing with its edit taken out; the new test in `make test`. Then the full host suite and `tools/build-uhsdr.sh` once if anything under `uhsdr/` changed.

## Rules for this job
- Work only in your worktree `~/Work/pmr171-wt/pwr-table` on branch `pwr-table` (made from `origin/master` by `tools/wt-new.sh`). Commit identity `trashphyer <trashphyer@pm.me>` (already set). Plain one-line messages, no trailers. Push after each commit.
- Commit this brief first as `docs/briefs/pwr-table.md` (fill in Written WHEN with `date -u`). Your report is `docs/reports/pwr-table.md`, at most 80 lines, pushed as it grows so a cut-off loses nothing.
- At the end: `git merge origin/master` (resolve nothing you do not own; if it conflicts outside your files, stop and say so), push, and open a DRAFT pull request with `gh pr create --draft` (title in plain words, body: what it does, how it was checked, what needs the owner at the radio). Never merge, approve or mark it ready.
- No TX: never key the radio, never run anything that writes the radio. No radio runs at all in this job. Never commit anything under `vendor/` or `swd/`. The stock image may be read only through `tools/stock-ana.sh`; never read the calibration sectors, the EEPROM or TX IF values, and never commit calibration values. Public repository: no personal details.
- Heavy builds only through `tools/build-uhsdr.sh` (one at a time on this machine; it waits its turn). While you work, build and run only the test binaries you change (for example `make -s -C firmware build/test_txprotect && firmware/build/test_txprotect`): one small test needs no lock. The full host suite runs once at the end, under the build lock: `flock -w 3000 "${XDG_RUNTIME_DIR:-/tmp}/pmr171-build.lock" tools/capped.sh make -s -C firmware check test`, never beside a build in the same worktree, run detached (`setsid -w nohup ... > build/pwr-table-tests.log 2>&1 &`) and waited on with `timeout 280 tail --pid=<pid> -f /dev/null` calls; the lock queue can be long, so never stop a run that is waiting for the lock. If you run out of budget while it waits, say so with its pid and log.
- Stock means Guohetec's firmware. What we take from the stock is checked against measurement and guarded by our own protections. Never guess: what you can't check, write as not known.
- Reply to the coordinator in at most 15 lines: result, branch, last commit, PR number, tests in one line, what needs the owner.
