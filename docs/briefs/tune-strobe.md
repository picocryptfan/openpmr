# tune-strobe: the stock's HF strobe and T icon during a tune, and what ts+0x142 is

Agent: pmr171-dev, Opus high. Call budget 35, hard: keep the last 8 for the report and the PR. Written 2026-12-16 04:12 UTC by the coordinator.

## Why
The owner's rule for the tuner: "We do what stock did." `tuner-cw-carrier` (draft PR #27) now keys the tune carrier in CW. `cw-band` (draft PR #33) found that ours holds the HF relay strobe (code 5) low in CW, as the stock does in CW, but our docs disagree on what `ts+0x142` is (`firmware/txcarrier/txcarrier.h:84` says the tune flag, `firmware/txswitch/txswitch.h:96` says the SWR sweep). If it is the tune flag, the stock pulses the strobe in a CW TUNE where ours would hold it low. And the T icon shows white while a tune runs, the same as "on" (`tuner-sim-check`, draft PR #32): what does the stock show?

## Read only
- `~/Work/pmr171-wt/cw-band/docs/reports/cw-band.md` and `~/Work/pmr171-wt/cw-drive-2/docs/reports/cw-drive-2.md` (read-only for you): the strobe lines.
- `~/Work/pmr171-wt/tuner-cw-carrier/docs/reports/tuner-cw-carrier.md` (read-only for you).
- `docs/stock-firmware.md`: the tuner bullet and the CW key-up path; the stock's code through `tools/stock-ana.sh`.

## What to do
1. From the stock's code: what writes and reads `ts+0x142` (the tune flag, the sweep, or both), with addresses.
2. The stock's HF strobe during a TUNE, in each mode it can tune from, and ours after #27 (tune in CW): the same or not, with file:line. If ours differs, the exact change for #27's branch, described (not made: #27's branch is another job's).
3. What the stock's T icon shows while a tune runs, and when it turns green or grey.
4. Correct the wrong header comment, and write the findings into `docs/stock-firmware.md` and the report `docs/reports/tune-strobe.md`.

## Checks (from `tools/merge-check.sh`)
- Docs and a header comment only: `flock -w 1500 "${XDG_RUNTIME_DIR:-/tmp}/pmr171-build.lock" tools/capped.sh make -s -C firmware check test` once if a header changes.

## Rules for this job
- Work only in your worktree `~/Work/pmr171-wt/tune-strobe` on branch `tune-strobe` (made from `origin/master` by `tools/wt-new.sh`). Commit identity `trashphyer <trashphyer@pm.me>` (already set). Plain one-line messages, no trailers. Push after each commit.
- Commit this brief first as `docs/briefs/tune-strobe.md` (fill in Written WHEN with `date -u`). Your report is `docs/reports/tune-strobe.md`, at most 80 lines, pushed as it grows so a cut-off loses nothing.
- At the end: `git merge origin/master` (resolve nothing you do not own; if it conflicts outside your files, stop and say so), push, and open a DRAFT pull request with `gh pr create --draft` (title in plain words, body: what it does, how it was checked, what needs the owner at the radio). Never merge, approve or mark it ready.
- No TX: never key the radio, never run anything that writes the radio. No radio runs at all in this job. Never commit anything under `vendor/` or `swd/`. The stock image may be read only through `tools/stock-ana.sh` (the stock analysis tool); never read the calibration sectors, the EEPROM or TX IF values, and never commit calibration values. Public repository: no personal details.
- Heavy builds only through `tools/build-uhsdr.sh` (one at a time on this machine; it waits its turn). Host tests through `tools/capped.sh` and under the build lock, one heavy job at a time on this machine (`flock -w 1500 "${XDG_RUNTIME_DIR:-/tmp}/pmr171-build.lock" tools/capped.sh make -s -C firmware check test`), never beside a build in the same worktree, and run detached (`setsid -w nohup ... > build/<job>-tests.log 2>&1 &`) and waited on with `timeout 280 tail --pid=<pid> -f /dev/null` calls: their run time is not known and can pass 280 s.
- Stock means Guohetec's firmware. What we take from the stock is checked against measurement and guarded by our own protections.
- Reply to the coordinator in at most 15 lines: result, branch, last commit, PR number, tests in one line, what needs the owner.
