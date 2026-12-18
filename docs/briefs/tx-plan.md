# tx-plan: one current list of every open TX power, TX meter and TX protection item, and the jobs to run now

Agent: pmr171-dev, Opus xhigh. Call budget 70, hard: keep the last 10 for the report and the PR. Written 16 Dec 2026 03:21 UTC by the coordinator.

## Why
The owner (16 Dec 2026): "Go full steam on tx, tx meter, tuner". About 90 TX reports exist (files in `docs/reports/` named tx-*, power-*, txc-*, cw-*, hf-power, pa-*, drive-gate, swr-*). Nobody holds one current picture. This job writes it, so the coordinator can start the right jobs at once. The tuner is a separate job (`tuner-plan`): leave it out except where TX power and the tuner meet.

## Read only
- `STATUS.md` § Pick up here (lines 31-45: "Found today", "Radio", "Radio rows owed") and § Waiting on me (the TX items: the tester's 10 m report, the radio tests held with the owner, the tester questions, the stock sitting).
- `docs/work-plan.md` § Phase 3.
- `docs/findings.md`: the lines on TX, power, meters, SWR.
- The newest report of each series (read its summary and Next sections, not whole files): tx-meter, tx-dots, power-steps-3, tx-power-plan, tx-power-b, hf-power, cw-drive, txc-fm-digi-3, tx-carrier-3, drive-gate, power-limit, swr-sweep, tx-review-6, tx-selftest-9dec, pa-study, tx-current, tx-cal-3, tx-vu-4, tx-protect, tx-fixes.
- GitHub issue #15 (`gh issue view 15`): a tester saw about 10 W on 10 m FM at a low power step. A separate job (`fm-10m`) investigates it now: list it, do not investigate it.
- Code only to settle a claim: `firmware/txcarrier/`, `uhsdr/mchf-eclipse/drivers/ui/pmr171/` glue named in the reports.

## What to write
`docs/reports/tx-plan.md`, at most 80 lines:
1. A table: each open item (power per step and mode and band, the meter's forward and reflected scale, CW drive, the watt limit, the SWR, temperature, supply and timer trips, VHF/UHF drive, the after-key-up dots), its state (done and seen on the radio / built, not run / open), the evidence (report or file:line, commit), and what settles it.
2. The owner's testing list for TX: numbered radio rows, each one key-up or one reading, lowest power first, 40 m into the antenna through the ATU unless the row says otherwise, nothing outside the ham bands. Mark rows already in STATUS Waiting on me with their date so none is asked twice.
3. Jobs agents can run now without the radio, best first: name, goal, files, model (Opus high for code, Sonnet for docs and tests), size in calls. These are what the coordinator starts next, so make each one a brief outline.
4. Anything a report claims that the code no longer shows, with file:line.
No code changes in this job.

## Rules for this job
- Work only in your worktree `~/Work/pmr171-wt/tx-plan` on branch `tx-plan` (made from `origin/master` by `tools/wt-new.sh`). Commit identity `trashphyer <trashphyer@pm.me>` (already set). Plain one-line messages, no trailers. Push after each commit.
- Commit this brief first as `docs/briefs/tx-plan.md` (fill in Written WHEN with `date -u`). Your report is `docs/reports/tx-plan.md`, at most 80 lines, pushed as it grows so a cut-off loses nothing.
- At the end: `git merge origin/master` (resolve nothing you do not own; if it conflicts outside your files, stop and say so), push, and open a DRAFT pull request with `gh pr create --draft` (title in plain words, body: what it does, how it was checked, what needs the owner at the radio). Never merge, approve or mark it ready.
- No TX: never key the radio, never run anything that writes the radio. No radio runs at all in this job. Never read or commit anything under `vendor/` or `swd/` dumps, calibration values, EEPROM or TX IF numbers. Public repository: no personal details.
- Heavy builds only through `tools/build-uhsdr.sh` (one at a time on this machine; it waits its turn). Host tests through `tools/capped.sh`.
- Stock means Guohetec's firmware. What we take from the stock is checked against measurement and guarded by our own protections.
- Reply to the coordinator in at most 15 lines: result, branch, last commit, PR number, tests in one line, what needs the owner.


## TX rows 30-61 (runner rows, 18 Dec 2026)
`run.py tx-row N ELF --antenna ... --owner-watching`; details in `docs/reports/cw-rows-runner.md` (30-53) and `docs/reports/rows-runner-2.md` (54-61).

- tx-row 30: #130 row 1: CW 7.030 MHz, offset mode 0, step 5, pitch 400 Hz
- tx-row 31: #130 row 1: CW 7.030 MHz, offset mode 0, step 5, pitch 750 Hz
- tx-row 32: #130 row 1: CW 7.030 MHz, offset mode 0, step 5, pitch 1500 Hz
- tx-row 33: #130 row 1: CW 7.030 MHz, offset mode 0, step 25, pitch 400 Hz
- tx-row 34: #130 row 1: CW 7.030 MHz, offset mode 0, step 25, pitch 750 Hz
- tx-row 35: #130 row 1: CW 7.030 MHz, offset mode 0, step 25, pitch 1500 Hz
- tx-row 36: #130 row 1: FM 7.030 MHz at step 5, beside the CW rows
- tx-row 37: #130 row 1: FM 7.030 MHz at step 25, beside the CW rows
- tx-row 38: #130 row 3: CW 7.030 MHz, step 25, pitch 750 Hz, offset mode 6
- tx-row 39: #130 row 3: CW 7.030 MHz, step 25, pitch 750 Hz, offset mode 7
- tx-row 40: #130 row 3: CW 7.030 MHz, step 25, pitch 750 Hz, offset mode 8
- tx-row 41: #130 row 4: TUNE in CW at step 5, 7.030 MHz
- tx-row 42: #130 row 5: CW, offset mode 0, zero-beat a known carrier, step 5
- tx-row 43: #130 row 5: CW, offset mode 3, zero-beat a known carrier, step 5
- tx-row 44: CW against FM on 40 m: CW at step 5, the owner's dial
- tx-row 45: CW against FM on 40 m: FM at step 5 on row 44's dial
- tx-row 46: CW against FM on 12 m: CW at step 5, the owner's dial
- tx-row 47: CW against FM on 12 m: FM at step 5 on row 46's dial
- tx-row 48: CW against FM on 80 m: CW at step 5, the owner's dial
- tx-row 49: CW against FM on 80 m: FM at step 5 on row 48's dial
- tx-row 50: fm-10m: FM 29.600 MHz at step 1, key-up 1 of 2
- tx-row 51: fm-10m: FM 29.600 MHz at step 1, key-up 2 of 2
- tx-row 52: step 1, FM on the owner's dial in 12 m: the antenna and SWR before rows 46-47
- tx-row 53: step 1, FM on the owner's dial in 80 m: the antenna and SWR before rows 48-49
- tx-row 54: cap-80m: FM at step 25 on the owner's 80 m dial: about 14 W expected (27 W before the cap)
- tx-row 55: cap-80m: CW at step 25 on row 54's dial: about 12 W expected (22 W before the cap)
- tx-row 56: cap-80m: FM on 40 m at step 25: as before the cap
- tx-row 57: pa-temp-limit: PTT with the PA temp limit under the PA's temperature: the key-up refused
- tx-row 58: tuner-plan 5: a long TUNE at the lowest step on the owner's 40 m dial
- tx-row 59: tuner-plan 7: after a power off and on, a 3 s key-up at step 1 on row 58's dial
- tx-row 60: tuner-plan 8: row 58's long TUNE at the lowest step on the owner's 20 m dial
- tx-row 61: tuner-plan 8: row 58's long TUNE at the lowest step on the owner's 80 m dial
