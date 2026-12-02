# mode-key-2: a double press of MODE opens the mode list

Agent: pmr171-dev, Opus high (code on the radio). Call budget 36, hard: about 4 for reading, 22 for code, tests and pictures, 5 for the checks, the last 5 for the report. Written 2 Dec 2026 00:19 UTC by the coordinator. Both repositories, no ARM builds (the coordinator builds the image), no device calls. `js8-tx-2` works beside you on the JS8 send glue, `pmr171_js8_ui.c`, the mockup's JS8 view and the panelsim `js8` scene: leave those alone. In `docs/screen-mockup.html` add your view without touching the JS8 one.

## Start

Your branch is `mode-key` in both repositories, in the worktree `/home/user/Work/pmr171-wt/mode-key` (main 878aace, fork d04e609f). It is already merged into master; keep committing on it. Read `docs/reports/mode-key.md` first: its Next is your plan.

## Why

The owner, 2 Dec 2026 about 00:16 UTC, on MODE: a press steps the list, hold flips LSB/USB (nets), "Is there a way we can include a double press for a command?" Agreed: a double press of MODE opens the mode list. A single press of MODE then acts only after a window of about 300 ms with no second press; every other key stays immediate.

## What to do

1. **The list:** the mockup's "Modes" view first (P171 Mono, the mockup's colours and key line), then the radio. In the list the knob and arrows move, a knob press or MENU picks that mode and closes (the same mode set-up as a MODE press: 523, DIGI's submode), MODE ticks whether a press shows it (the last one on can't go off). The list has no double action, so MODE is immediate inside it.
2. **The double press:** a double event in `firmware/keys` (and its glue in `pmr171_keys_glue.c`), only for keys whose map in the current view has a double action, so every other key keeps its timing. The window is a named constant. Host tests: a single press acts after the window; two presses inside it give one double and no step; a hold still gives the long press (the sideband flip); a press, then a hold inside the window; the hand mic's keys behave the same.
3. **SET:** the "MODE key" row opens the same list.
4. **The link:** a host test or a read of the code showing the settings read and write of id 553 work as for other config ids; fix it if not.
5. **Pictures:** a panelsim scene for the list, `check.py` (detached, waited with `timeout 590 tail --pid`), `mockup-shot.js` for the new view, `compare.py`; look at the picture yourself and list what differs.

If the budget runs short, the order is 1, 2, 3, then 4 and 5.

## Leave alone

The store, `uhsdr_flash.c`, `MPU_Config`, the linker script, `firmware/txpolicy/`, the TX path, the JS8 and FT8 send code. Never the serial EEPROM or flash sectors 0, 14 or 15. Commit nothing from `vendor/` or `swd/`, no PNGs. Any header with `<stdbool.h>` goes after UHSDR's headers (`tools/check-boolorder.py`).

## Checks

On the final commits: panelsim `check.py` all scenes pass; detached, `setsid -w nohup sh -c 'make -s -C firmware check test > $CLAUDE_JOB_DIR/tmp/modekey2-checks.log 2>&1' >/dev/null 2>&1 & echo $!`, waited in one call with `timeout 590 tail --pid=<pid> -f /dev/null; tail -3 $CLAUDE_JOB_DIR/tmp/modekey2-checks.log` (the machine is loaded: allow two waits). A check still running at your budget's end is a gap: stop starting new work in time to see it finish.

## Report

Add to `docs/reports/mode-key.md` (at most 45 lines in all): each item with commits and tests, what still differs from the mockup, the device check updated, Next. Branch `mode-key` pushed in both repositories. Hand back at most 5 lines.
