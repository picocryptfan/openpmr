# ui-apps-fix: the link prompt's panel key, and the review's open questions

Agent: pmr171-dev, Opus high (a remote-control accept path and TX settings). Call budget 20, hard: about 5 for reading, 9 for code and tests, 3 for the checks, the last 3 for the report. Written 1 Dec 2026 20:46 UTC by the coordinator. In the worktree `~/Work/pmr171-wt/ui-apps` (branch `ui-apps` in both repositories; its jobs finished): commit and push there. No builds, no device calls.

## Why

`docs/reports/ui-apps-review.md` (commit f08a3dd): `Pmr171Oproto_PanelKey` (fork `drivers/pmr171/pmr171_oproto_glue.c`, about line 466) answers a link's accept prompt from our key glue's ◀ and ▶, but:

- it dropped the `Pmr171Keys_FromPanel` check `Pmr171Oproto_Key` makes (about line 441), so a LEFT or RIGHT a link sends could answer the link's own control request;
- it takes every press as begun 2000 ms ago, so the prompt's 300 ms guard makes any answer sooner than 2.3 s after the prompt appears silently do nothing.

## What to do

1. **Panel only:** `PanelKey` refuses a press that wasn't the panel's, the same check as `Pmr171Oproto_Key`; for the mic's prompt too.
2. **The real start:** pass when the press really began (the key glue's own record of it: `km_state`, or a small getter beside `Pmr171Keys_FromPanel`), so an answer 300 ms or more after the prompt appears counts and one sooner doesn't. A host test if the guard's code (`key_in`, `firmware/opctl/`) has one: a press 0.5 s after the prompt accepted, one begun before it refused, a link's key refused.
3. **The review's open questions**, each answered with file and line, fixed if needed: every reader of `tx_disable` (nothing but the TX path's refusal changes with it); a stored TX range or region out of range falls back to filters; `opctl_shown` sets the prompt's start time once per prompt, not on each redraw (a redraw resetting it would push the guard out forever).
4. **Plan:** add to "the apps grid and its screens" in `docs/device-runs.md`: answer a prompt about 1 s after it appears, accepted.
5. **Report:** add a "Fixes" section to `docs/reports/ui-apps.md`, at most 10 lines: each item, commits, tests.

## Leave alone

`firmware/txpolicy/` unless item 3 finds a fault (then say so first in the report). The panel and spectrum drivers. Never the serial EEPROM, never flash sectors 0, 14 or 15. Commit nothing from `vendor/` or `swd/`.

## Checks

On the final commits, by hand: the changed fork files with `arm-none-eabi-gcc -fsyntax-only -Wall -Wextra` as `ui-apps` did, and the host tests you touched (`make -s -C firmware build/test_<name> && ./build/test_<name> | tail -2`). Not the whole `make check test`: the coordinator's merge check runs it, and the builds.

## Done when

Branch `ui-apps` is pushed in both repositories with those checks passing. Hand back at most 5 lines.
