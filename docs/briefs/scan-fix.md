# scan-fix: ◀ ▶ hold shows the scan but the frequency never moves

Agent: pmr171-dev, Opus high (code that runs on the radio). Call budget 28, hard: about 6 for reading, 14 for the code and host tests, the last 6 for the report. Written 2 Dec 2026 06:17 UTC by the coordinator. Both repositories, no ARM builds, no panelsim, no full suite, no device calls: merge check 4 runs on this machine until about 06:50 UTC, so run only the host tests you need by name (`make -s -C firmware test_scan test_chanui test_uikeys`, or as the makefile names them). `modes-set` works beside you on the Modes list and its panels: leave those alone. Past about 150k tokens of context with work left: commit, push, write what's left in the report, stop.

## Start

Worktree `/home/user/Work/pmr171-wt/scan-fix`, branch `scan-fix` in both repositories (main be09670, fork 5639d76b). Read `docs/reports/keys-1.md` (item on ◀ ▶ and the scan) and `docs/reports/keys-1b.md` (the scan settings, config ids 554-560) first.

## The owner (2 Dec 2026 about 06:15 UTC, on image U)

"Scan says its going down or up but does nothing." So the alert draws (chanui got LEFT_LONG/RIGHT_LONG and started the scan) but the frequency doesn't step.

## What to do

1. **Find why**, from the code path on the radio: the hold → chanui → `firmware/scan/scan.c` → the glue that ticks it and tunes. Candidates to rule in or out, and say which: the engine's tick is never called from the radio's main loop (only from the host tests); the tune callback sets a value UHSDR never applies (it needs the same path the knob and ◀ ▶ press use); the step is 0; a time unit mix-up (ms against ticks) makes the dwell endless; the signal test (S5) reads a level in the wrong units, so every channel looks busy and the scan sits; the settings at 554-560 read back 0 or out of range (the store still fails on U, so read-back values can be blank). Any value read from the config is clamped to its range with the keys-plan default.
2. **Fix it** so a band scan in VFO mode steps by the tuning step through the band, both ways, pausing on a signal per the settings; a memory scan in channel mode steps used channels. A host test that fails on today's code and passes on the fix (in test_scan or test_chanui), through the same calls the glue makes, if the glue's part can be reached; else say how the device run checks it.
3. If calls remain: the alert shows the frequency it's on while scanning, if that's a line change only.

## Leave alone

Every key's press and hold (the owner: no more hold changes), the Modes list, `firmware/txpolicy/`, the TX path and PTT, the store and `uhsdr_flash.c`, `MPU_Config`, the linker script, start-up code, the main view's layout and fonts, the mockup. Never the serial EEPROM or flash sectors 0, 14 or 15. Commit nothing from `vendor/` or `swd/`, no PNGs. Any header with `<stdbool.h>` goes after UHSDR's headers. If a new glue call is linked by panelsim, add its stub to `tools/panelsim/main/stubs.c`.

## Report

`docs/reports/scan-fix.md`, at most 25 lines: the cause in plain words, each item with commits and tests (by name, with counts), what the device run should check, Next. Branch pushed in both repositories. Hand back at most 5 lines.
