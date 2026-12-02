# keys-1: the new key map, repeat while held, dial lock, scanning on ◀ ▶

Agent: pmr171-dev, Opus high (code that runs on the radio, next to the TX keys). Call budget 50, hard: about 8 for reading, 28 for the code and host tests, 6 for the checks, the last 8 for the report. Items in priority order: if calls run short, the last ones go undone and go in Next. Written 2 Dec 2026 03:52 UTC by the coordinator. Both repositories, no ARM builds (the coordinator builds), no device calls. `ui-finish` works beside you on the main view's drawing and the mockup: leave both alone. Past about 150k tokens of context with work left: commit, push, write what's left in the report, stop.

## Start

Worktree `/home/user/Work/pmr171-wt/keys-1`, branch `keys-1` in both repositories (main from `keys-plan` 34ad5f3, fork `pmr171` 7e56d997). Read `docs/keys-plan.md` (the plan: build it) and `docs/reports/keys-plan.md` §1 (what the code does today, with the symbols) first.

## The owner's choices

The plan's three questions are with the owner. Until the coordinator says otherwise, build the defaults: the knob hold is dial lock and the apps move to the knob's double press; a ◀ ▶ press starts the scan and a hold opens its settings; AF hold is mute. Keep each of these one table entry, so a different answer is a one-line change. BAND hold's channels list is job 2: here BAND hold enters channel mode (today's AF hold) until that list exists.

## What to do

1. **The key driver:** a hold that repeats while the key stays down (▲ ▼: 10 steps each repeat, first repeat at the hold time, then about 5 a second), and a double press on the knob/MENU code with MODE's wait. Host tests for both.
2. **The map** as the plan's table and "What moves", except BW hold's screen layouts and the channels list (job 2): ◀ ▶ scan in both modes (VFO: the band; channel mode: the channels, skipping those marked skip); while scanning, ◀ ▶ skips on that way, and any other key, a knob turn or PTT stops it and does only that; dial lock on UHSDR's `ts.frequency_lock`, locking only the knob and the four arrows; mute; attenuator 0/10/20 dB; auto notch on NR hold; DSP hold also turns notch off; SPLIT press on/off, hold quick split (1 kHz CW and data, 5 kHz SSB), double press the split panel; R/X hold opens the RIT/XIT offset panel under its right title. Host tests for each change in the map.
3. **Scan settings:** config ids appended after the last used one (say them; the store's layout checks pass), defaults as the plan; the range between two channels in the scan engine; the priority channel check. Rows in SET and the web app's link as far as the budget allows; the settings view on ◀ ▶ hold may be a list of SET rows for now.
4. **Per-mode settings behind MODE** (Modes list, ▶ opens the mode's settings), if calls remain; else Next.

## TX safety

The holds that send (TUNE, `.`, 1-4) stay as they are, and no press or repeat ever sends. PTT stops a scan by reading PTT's state only: don't change how PTT keys or anything in the TX path. A scan never keys.

## Leave alone

`firmware/txpolicy/`, the TX path, the store and `uhsdr_flash.c`, `MPU_Config`, the linker script, start-up code, the main view's drawing (`firmware/mainview/`) and the mockup. If the "Locked" key line or the yellow scanning label needs drawing, list it in Next. Never the serial EEPROM or flash sectors 0, 14 or 15. Commit nothing from `vendor/` or `swd/`, no PNGs. Any header with `<stdbool.h>` goes after UHSDR's headers.

## Checks

On the final commits: panelsim `check.py` (detached, waited with `timeout 590 tail --pid`); detached, `setsid -w nohup sh -c 'make -s -C firmware check test > $CLAUDE_JOB_DIR/tmp/keys1-checks.log 2>&1' >/dev/null 2>&1 & echo $!`, waited in one call with `timeout 590 tail --pid=<pid> -f /dev/null; tail -3 $CLAUDE_JOB_DIR/tmp/keys1-checks.log` (allow two waits). Write the checks line only from the finished log. Leave no process running.

## Report

`docs/reports/keys-1.md`, at most 40 lines: each item with commits and tests, the config ids, what's left for job 2, Next. Branch pushed in both repositories. Hand back at most 5 lines.
