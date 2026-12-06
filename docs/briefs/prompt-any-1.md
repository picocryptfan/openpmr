# prompt-any-1: the radio's "allow control?" prompt seen and answered from every screen

Agent: pmr171-dev, Opus high (code in the image that guards who controls and keys the radio). Call budget 30, hard: 5 for reading, 12 for the fix and its tests, 13 for the checks and the report. Run times: each build 3-6 min (builds queue on a lock; the coordinator may be building), panelsim about 5 min, `make check test` 5-15 min. Run each long one detached and wait in calls of at most 280 s; the waits count in the budget. Written 06 Dec 2026 04:47 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Why

The owner wants to run the radio from a laptop or phone, and found the on-radio steps clunky ("Connect on radio doesn't show up and its clunky", 5 Dec). When an app asks for control, the radio shows "Allow <name> ... to control and transmit?" and the operator answers ▶ (allow) or ◀ (refuse) (`docs/protocol.md` §2 item 3 and §5 item 7). Today that only works from the main screen.

## What the code does now (main 4d7fd239, fork a80321c4)

- `uhsdr/mchf-eclipse/drivers/pmr171/pmr171_uikeys_glue.c:640-672`: the key loop sends a key to the firmware update first, then to the menu (`ts.menu_mode`, `continue`), a mode's screen (`Pmr171UiModes_Up`), the Apps screens (`Pmr171UiApps_Up`), and only then, in an `else if` after the Apps branch, `k == UK_LR && !l && Pmr171Oproto_PanelKey(a > 0)`. So with the menu, a text or FT8 screen or the Apps grid up, ▶ and ◀ never reach the prompt: ▶ moves in the menu, and the prompt times out after 60 s.
- `pmr171_oproto_glue.c:429-450` `panel_poll` draws the prompt (`shown_what` 1 a port's, 3 the Bluetooth mic's) and redraws it every 250 ms; `opctl_shown` starts the 300 ms key guard once. Nothing lights a dark screen (no `UiDriver_LcdBlankingStartTimer` in that file), so on a blanked screen the prompt can't be seen. `Pmr171Oproto_PanelKey` is at 508-520.
- panelsim stubs `Pmr171Oproto_PanelKey` (`tools/panelsim/main/scene.c:45`).

## What to change

Worktree `/home/user/Work/pmr171-wt/prompt-any`, branch `prompt-any` in both repositories.

1. While a prompt is up (port or mic), a short ▶ or ◀ from the radio's own keys answers it whatever screen is up: before the menu, mode, Apps and channel screens take the key. A link's own keys never answer it (as now). With no prompt up, every key goes where it goes today; the take-back (◀ while a link has control) stays as it is now.
2. When a prompt first shows, a dark screen lights (as `pmr171_fwupdate_glue.c:89` does for the update question), and it stays lit while the prompt is up.
3. Tests: a host or panelsim test that fails before the fix: with the menu (and one other screen) up and a prompt asking, ▶ goes to the prompt and not the menu; with no prompt, ▶ still moves the menu. Say whether it failed before.

## Leave alone

`web/`, `pmr171/` (the CLI), the store's format, `tools/swd/`, the protocol, `opctl`'s rules (guard, timeout, refusal hold-off), the firmware update's key handling. Don't change the release name, TX Lock's default or the TX range's default. Sectors 0, 14 and 15 and the serial EEPROM: never erased or written. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md`. Scratch under `$CLAUDE_JOB_DIR/tmp/pa-*`. Every test, simulator and runner through `tools/capped.sh`. Stop every run you start.

## Checks

- `tools/build-uhsdr.sh firmware-pmr171`, then `firmware-pmr171-rx`, then `both`, once each and never two at a time: warnings 37, 37 and 38, no bool order FAIL; `tools/check-pmr171-layout.sh` on each pmr171 ELF, bank 1 free.
- `~/Work/.venv/bin/python -I tools/panelsim/check.py` through `tools/capped.sh`: rc 0, every scene passing, with the count.
- `make -s -C firmware check test` through `tools/capped.sh`, only if a file it compiles changed: rc 0.

Commit and push after each step, in both repositories where both change.

## Report

`docs/reports/prompt-any.md`, at most 20 lines: the cause, the fix, the tests and whether each failed before, the checks with results, a one-line device check for the coordinator (which SWD keys to press, which symbol to read), Next. Commit it alone, push both branches. Hand back at most 4 lines.
