# settings-check: a read-only SWD read of the settings store (values by id, the band dials) and the key slots' state

Agent: pmr171-dev, Opus high (a tool that reads the store holding the user's settings and key slots). Call budget 40, hard: 8 for reading, 20 for the code and tests, 12 for checks and the report. Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026): every claim with its source. Written 11 Dec 2026 by the coordinator.

## Why
radio-check-8 and -9 couldn't read the stored band dials: no read-only tool decodes the settings store, so where a value was lost (RAM, the store, the load) could only be inferred. `store-check` (`tools/swd/run.py`) judges the channel store only; settings and key slots aren't covered.

## Start
Worktree `/home/user/Work/pmr171-wt/settings-check`, branch `settings-check` (main only; the fork is read only). Read by search: `store-check` and its tests in `tools/swd/` (`test_run.py`), the firmware's settings store (the fork's flash EEPROM emulation and `Pmr171Flash_*`, the sectors it uses, page headers, variable records, which page is live, how a value's latest record is found), the band dial ids (`ui_configuration.c`: the band frequency and mode ids, VFO A and B), the key slot store (`firmware/keyslot/`), `docs/reports/keyslot-fix.md`, `docs/device-runs.md` § Guards.

## What to do
A row (`settings-read`, or `store-check --settings`) that reads the settings store's sectors over SWD, read only, judges them by the firmware's own rules (valid, which page is live, torn records), and prints: a given id's latest value (`--id N`, several allowed), or the band dials and modes for VFO A and B (`--dials`). Key slots: per slot only its number, empty or in use, and the firmware's own integrity verdict; **never a key's bytes, length beyond in-use, or anything derived from them** (they are secrets). Host tests on made-up sectors: a valid store, a torn record, a value updated twice (the latest wins), the dials decoded, a key slot in use printed without its bytes (the test fails if any key byte reaches the output). Each check fails with its line taken out. No device run in this job.

## Leave alone
Firmware code, `uhsdr/`, `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`, `vendor/`, `swd/`. No device. Scratch under `$CLAUDE_JOB_DIR/tmp/sc-*`.

## Checks and report
`tools/capped.sh python3 -I -m pytest -q tools/swd`: all pass, with the count; the row added to `docs/device-runs.md`'s table. Report `docs/reports/settings-check.md`, at most 15 lines. Commit and push branch `settings-check`. Hand back at most 3 lines.
