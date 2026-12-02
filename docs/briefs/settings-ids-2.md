# settings-ids-2: settings-ids compiled and checked, then CW break-in and FreeDV squelch

Agent: pmr171-dev, Opus high (code that changes the radio's settings). Call budget 30, hard: about 2 for reading, 8 for making item 1 build and pass, 12 for item 3, 3 for the checks, the last 5 for the report. Written 2 Dec 2026 10:56 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left in the report, stop.

## Start

Worktree `/home/user/Work/pmr171-wt/settings-ids`, branch `settings-ids` in both repositories, carrying on from `docs/briefs/settings-ids.md` (read its Leave alone) and `docs/reports/settings-ids.md`. Nothing on the branch has compiled yet.

## What to do

1. **Make it build:** `make -s -C firmware build/test_uiapps` fails to link: `test_uiapps.c` uses `uk_steps` and `uk_step_index`, which its Makefile recipe doesn't link (the coordinator's run, 11:00 UTC). Fix it (link what it needs, or keep the step table where test_uiapps can reach it), then build and run `test_uiapps`, `test_menuwalk`, `test_rxpanel` and any other host test the branch touched, by name, all passing.
2. **The fork compiled:** panelsim `check.py` (it builds the fork's glue for the host) and the ARM build `tools/build-uhsdr.sh firmware-pmr171-rx` with `tools/check-pmr171-layout.sh` for the free bytes. Fix what fails.
3. **Item 4 of the first brief:** CW break-in and FreeDV squelch on or off, each a stored value and then a menu row, a `UiMenu_UpdateItem` case, a host test and its web page row; if either needs more than a value and a row, put it in Next.

## Checks

By-name host tests run at any time. Panelsim, the ARM build and `make -s -C firmware check test` wait for the merge check's lock in the same command: `flock -w 590 ~/Work/pmr171-open-source/build/merge-check.lock true`; if it times out, don't wait again: commit, push, and hand back with those checks listed as not run. Then `timeout 300 node --test web/test/` all pass, `make -s -C firmware check test` once at the end. Run each in the foreground with a `timeout` under 590 s per call, or detached and waited with `timeout 590 tail --pid` in later calls; never hand back with one still running. Write each checks line only from a finished log.

## Report

Add to `docs/reports/settings-ids.md` (whole file at most 35 lines): each item with commits and tests (by name, with counts), settings the web app reaches, free bytes, Next. Branch pushed in both repositories. Hand back at most 5 lines.
