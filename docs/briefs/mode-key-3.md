# mode-key-3: the Modes list in the mockup and the pictures; the link's id 553

Agent: pmr171-dev, Opus high. Call budget 26, hard: about 4 for reading, 14 for the view, the scene, the pictures and the link check, 3 for the checks, the last 5 for the report. Written 2 Dec 2026 00:50 UTC by the coordinator. Both repositories, no ARM builds (the coordinator builds the image), no device calls. `rx-waterfall-2` works beside you on the panel bus, `ui_spectrum.c`, the Spectrum panel and the mockup's `drawSpec`: leave those alone.

## Start

Worktree `/home/user/Work/pmr171-wt/mode-key-3`, branch `mode-key-3` in both repositories (from master and `pmr171`, which hold mode-key-2). Read `docs/reports/mode-key.md` first: its "Not done" and Next are your plan.

## What to do

1. **Mockup:** a "Modes" view in `docs/screen-mockup.html` drawn as the radio draws the list today (P171 Mono, the mockup's colours, the key line: knob moves, MODE ticks, MENU picks), opened by MODE twice in the mockup too. If the radio's list and the screen plan disagree, the mockup follows `docs/screen-plan.md` and you say what the radio must change.
2. **Pictures:** a panelsim scene for the list (one with a mode unticked), `check.py` (detached, waited with `timeout 590 tail --pid`), `mockup-shot.js` for the new view, a `compare.py` entry; look at both pictures yourself and list what differs. Fix small differences in the radio's drawing; list the rest.
3. **The link:** read the `OP_SET_VALUE` and get-value handling in `pmr171_oproto_glue.c` (around line 777) for id 553: range, store write, the radio's own copy updated so the next MODE press uses it, a bad value (0, or bits above the mode count) refused. Fix it if not; a host test if one exists for another config id's write, else say why not.

If the budget runs short, the order is 3, 1, 2.

## Leave alone

The store, `uhsdr_flash.c`, `MPU_Config`, the linker script, `firmware/txpolicy/`, the TX path, the JS8 and FT8 code, `firmware/keys` timing (settled). The other long presses (a separate job waits on the owner). Never the serial EEPROM or flash sectors 0, 14 or 15. Commit nothing from `vendor/` or `swd/`, no PNGs. Any header with `<stdbool.h>` goes after UHSDR's headers.

## Checks

On the final commits: panelsim `check.py` all scenes pass; detached, `setsid -w nohup sh -c 'make -s -C firmware check test > $CLAUDE_JOB_DIR/tmp/modekey3-checks.log 2>&1' >/dev/null 2>&1 & echo $!`, waited in one call with `timeout 590 tail --pid=<pid> -f /dev/null; tail -3 $CLAUDE_JOB_DIR/tmp/modekey3-checks.log` (allow two waits). Write the checks line only from the finished log. A check still running at your budget's end is a gap: stop starting new work in time to see it finish. Leave no process running when you hand back.

## Report

Add a part 3 to `docs/reports/mode-key.md` (at most 55 lines in all): each item with commits and tests, what still differs from the mockup, Next. Branch `mode-key-3` pushed in both repositories. Hand back at most 5 lines.
