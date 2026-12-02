# ui-finish-2: fit everything to the bigger text, then the scope floor

Agent: pmr171-dev, Opus high (code that runs on the radio). Call budget 40, hard: about 5 for reading, 22 for the drawing, tests and pictures, 5 for the checks, the last 8 for the report. Items in priority order: if calls run short, the last ones go undone and go in Next. Written 2 Dec 2026 03:57 UTC by the coordinator. Both repositories, no ARM builds (the coordinator builds), no device calls. `keys-1` works beside you on the keys, their map and the scan: leave those alone. Past about 150k tokens of context with work left: commit, push, write what's left in the report, stop.

## Start

Worktree `/home/user/Work/pmr171-wt/ui-finish-2`, branch `ui-finish-2` in both repositories (main from `ui-finish` d575d0b, fork from `ui-finish` c72f24a9). Read `docs/reports/ui-finish.md` (Next) first. The owner's rules: the frequency stays its size, the rest of the text is bigger (done), the top area may grow past a quarter if the text needs it, no divider under the top area.

## Seen by the coordinator in `build/panelsim/cmp_main.png` (ui-finish's pictures)

- Radio: the key line runs off the right edge ("… press step BA" cut). The spectrum's two frequency labels (14.050, 14.090) sit on the trace at the spectrum's bottom, and "-50 dBm" on its top left; the mockup puts its edge labels on a dark band at the top of the waterfall, clear of the trace.
- Mockup: on the VFO line "STEP 500 Hz" is cut to "EP 500 Hz" by the B frequency before it.

## What to do

1. **Nothing cut or overlapping** at the new sizes, in the mockup and the radio: the key line fits 320 px in every view that has one (shorter words or fewer items; keep what each key does as it reads now, since `keys-1` changes the uses: say which lines you shortened); `MV_CW` from the 14 px advance and the split marks and volts it places; the mockup's `drawBar` at 16 rows; the VFO line's items spaced so none covers another; the spectrum's edge labels and dB label placed as the mockup places them. Check every scene's picture, not only main, and list what you fixed.
2. **The scope floor:** the noise floor about 5 rows up from the spectrum's bottom, as the mockup's `drawSpec` (a floor target in the scope AGC line, per the report's Next); a host test if the AGC step is testable.
3. **fonts-2 item 3:** the red TX triangle on the spectrum when split is on, and the fill-count scene (`docs/briefs/fonts-2.md` item 3).
4. **ui-diffs part 2, Next 1:** `spec` and `wf` pictures compared; fix small differences, list the rest.

## Leave alone

The keys and their map, the scan, `firmware/keys/`, the uikeys glue's key handling (its drawing may change), the store and `uhsdr_flash.c`, `MPU_Config`, the linker script, start-up code, `firmware/txpolicy/`, the TX path. Never the serial EEPROM or flash sectors 0, 14 or 15. Commit nothing from `vendor/` or `swd/`, no PNGs. Any header with `<stdbool.h>` goes after UHSDR's headers.

## Checks

On the final commits: panelsim `check.py` all scenes pass (detached, waited with `timeout 590 tail --pid`); detached, `setsid -w nohup sh -c 'make -s -C firmware check test > $CLAUDE_JOB_DIR/tmp/uifinish2-checks.log 2>&1' >/dev/null 2>&1 & echo $!`, waited in one call with `timeout 590 tail --pid=<pid> -f /dev/null; tail -3 $CLAUDE_JOB_DIR/tmp/uifinish2-checks.log` (allow two waits). Write the checks line only from the finished log. A check still running at your budget's end is a gap: stop starting new work in time. Leave no process running.

## Report

`docs/reports/ui-finish-2.md`, at most 40 lines: each item with commits and tests, what still differs from the mockup, Next. Branch pushed in both repositories. Hand back at most 5 lines.
