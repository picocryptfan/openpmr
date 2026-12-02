# keys-1b: the CW settings path, the scan settings, and keys-1's checks

Agent: pmr171-dev, Opus high (code that runs on the radio, next to the TX keys). Call budget 35, hard: about 5 for reading, 18 for the code and host tests, 6 for the checks, the last 6 for the report. Items in priority order. Written 2 Dec 2026 04:10 UTC by the coordinator. Both repositories, no ARM builds (the coordinator builds), no device calls. `ui-finish-2` works beside you on the main view's drawing, the scope and the mockup: leave those alone. Past about 150k tokens of context with work left: commit, push, write what's left in the report, stop.

## Start

Worktree `/home/user/Work/pmr171-wt/keys-1b`, branch `keys-1b` in both repositories (from `keys-1`: main 1c3fc72, fork 0d6c9736). Read `docs/reports/keys-1.md` (Next) and `docs/keys-plan.md` first.

## The owner's rules (2 Dec 2026 about 04:05 UTC)

BAND hold becomes channels "as long as we know how to access the cw settings". "Besides what I said or explicitly agreed to let's not change any more of the long button presses now." So: no key's press or hold changes in this job beyond item 1's ▶ inside the Modes list.

## What to do

1. **The CW keyer path** (the owner's condition, first): the Modes list, on CW, ▶ opens the CW keyer panel `UK_P_CW` (keys-1's Next 3: uikeys `modes_key`, row `UK_MD_CW`, then the glue opens it as a panel); also a SET row and the web app's link to the same settings. Host tests: the path opens the panel; test_uikeys no longer marks the panel unreachable.
2. **Scan settings** as SET rows and the web app: config ids from 554 (`EEPROM_FIRST_UNUSED`; keep uiapps' `_Static_assert`s on `UA_ID_END` and `UK_ID_MODE_KEYS` true and say the ids), defaults as `docs/keys-plan.md` (range: the band; on a signal: wait until it drops, then 2 s; level S5; 5 s on a signal; priority off, checked every 3 s). The range between two channels and the priority check in the scan engine if calls remain; else Next.
3. **The checks keys-1 did not run**, on your final commits (they cover keys-1's code too).

## Leave alone

`firmware/txpolicy/`, the TX path and PTT, the store and `uhsdr_flash.c`, `MPU_Config`, the linker script, start-up code, `firmware/mainview/`, the scope and the mockup. Never the serial EEPROM or flash sectors 0, 14 or 15. Commit nothing from `vendor/` or `swd/`, no PNGs. Any header with `<stdbool.h>` goes after UHSDR's headers.

## Checks

panelsim `check.py` (detached, waited with `timeout 590 tail --pid`); detached, `setsid -w nohup sh -c 'make -s -C firmware check test > $CLAUDE_JOB_DIR/tmp/keys1b-checks.log 2>&1' >/dev/null 2>&1 & echo $!`, waited in one call with `timeout 590 tail --pid=<pid> -f /dev/null; tail -3 $CLAUDE_JOB_DIR/tmp/keys1b-checks.log` (allow two waits). Write the checks line only from the finished log. Leave no process running. Pushes of your branch work (the pre-push guard only checks master and pmr171); if a push is refused, stop and say so.

## Report

`docs/reports/keys-1b.md`, at most 30 lines: each item with commits and tests, the CW path in the owner's words (which keys), the config ids, Next. Branch pushed in both repositories. Hand back at most 5 lines.
