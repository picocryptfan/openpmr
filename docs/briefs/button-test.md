# button-test: every key's press and hold, checked on the radio with the owner

Agent: pmr171-dev, Sonnet (a test record). Call budget 25, hard: 8 for reading, 10 for writing, 7 for checks, commits and the report. Written 7 Dec 2026 03:14 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

The owner, 7 Dec 2026: "We should do a button functionality test again tomorrow to make sure we are on the same page." A short press of the power key did nothing on test.6, where the key table gives it the meter choice. This job writes the checklist the owner and the coordinator run together on 7 Dec; it does not touch the radio.

## Start

Worktree and branch `button-test` from master. Read by grepping and reading ranges only: `firmware/uikeys/uikeys.c` (the key table, about lines 15-40, and what each action does), `firmware/uikeys/uikeys.h`, `docs/keys-plan.md` (headings first), `docs/reports/keys-1.md`, `docs/reports/hold-trace.md` (how key codes were traced over SWD while the owner pressed), and the key labels in `docs/hardware-reference.md`. The printed labels on the radio's face, right of the screen: AF, RF, R/X, MODE, up, TUNE, left, MENU, right, A/B, down, NR, DSP, PA, BW; plus the power key and the knob's press. Find where BAND, SPLIT, NUM and DOT live (keypad, microphone or other) and say so.

## What to write

`docs/button-test-2026-12-07.md`, at most 90 lines: one row per key and per press and hold (and the knob's turn and press), on the main screen first, then the same keys inside a list (Settings) and a panel, where the table says they act differently. Columns: the key by its printed label, press or hold, what should happen in plain words, the key code the trace should show, and two empty columns, "What the radio did" and "Code seen". Above the table: how the coordinator runs the SWD trace while the owner presses (the tool and row from `hold-trace.md`, read only, no writes), the hold time that counts as a hold, and that sound stays muted and nothing is keyed (TUNE's hold and DOT's hold key the transmitter: mark them "skip: TX" unless the owner approves that key-up there and then). Below it: known faults to look at (the power key's short press, item 12 of `docs/test-pass-2026-12-06.md`).

## Leave alone

Code, firmware, `uhsdr/`, `web/`, `app/`, `tools/`, `STATUS.md`. No device, no `openocd`. Scratch under `$CLAUDE_JOB_DIR/tmp/bt-*`.

## Checks

Every key in the table has its rows (a script that counts them against the table); the line limit; no row says a TX key is pressed without "skip: TX".

## Report

`docs/reports/button-test.md`, at most 10 lines: the file, the checks, anything in the sources that disagreed (a label with no key in the table, a table entry with no key on the radio). Commit it alone, push. Hand back at most 3 lines.
