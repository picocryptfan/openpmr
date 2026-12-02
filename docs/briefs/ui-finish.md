# ui-finish: the main view's last differences from the mockup

Agent: pmr171-dev, Opus high (code that runs on the radio). Call budget 45, hard: about 6 for reading, 26 for the drawing, tests and pictures, 5 for the checks, the last 8 for the report. Items in priority order: if calls run short, the last ones go undone. Written 2 Dec 2026 about 03:28 UTC by the coordinator. Both repositories, no ARM builds (the coordinator builds), no device calls. `store-14` works beside you on the flash store: leave it alone.

## Why

The owner, 2 Dec 2026, wants the UI and the tests nearly done before TX is turned on. On image R3 the layout is already the owner's split (top rows 0-59, spectrum 60-119, waterfall 120-239: `firmware/mainview/mainview.c`), but in their photo the top area looks bigger than a quarter: the spectrum's trace sits in its lower half, so the empty band above it reads as part of the top area.

## Start

Worktree `/home/user/Work/pmr171-wt/ui-finish`, branch `ui-finish` in both repositories (from master and `pmr171`). Read `docs/reports/fonts-2.md` and `docs/reports/ui-diffs.md` (Next of each) first.

## What to do

1. **The boundary:** a 1 px line across the full width where the top area ends (row 59, in the mockup's grid or frame colour), in the mockup's `vMain` first, then the radio. The spectrum's trace placed as the mockup's `drawSpec` places it (noise floor and peaks at the same heights in its 60 rows): find UHSDR's own scaling (reference level, dB range, the scope's AGC) and set it, rather than drawing a new trace. Pictures: `mockup-shot.js` and panelsim for the main view, `compare.py`; look at both and list what differs. If the top area's height is still a constant anywhere, make it one value so a later change to it moves the rest by the thirds rule.
2. **fonts-2 item 3:** the red TX triangle on the spectrum when split is on (the scope's redraw path is settled now that `rx-panel-dma` is merged); the background: the mockup's `C.bg` against the radio's black. Do whichever is one constant: if the radio's clears can't all change cheaply, set the mockup's `C.bg` to black and say so. The fill-count scene (`docs/briefs/fonts-2.md` item 3).
3. **ui-diffs part 2, Next 1:** `spec` and `wf` pictures compared; fix small differences, list the rest. The S-meter scale's top mark (+40 or +60) as the mockup has it.

## Leave alone

The store, `uhsdr_flash.c`, `MPU_Config`, the linker script, start-up code, `firmware/txpolicy/`, the TX path, the keys and their long presses (parked by the owner). Never the serial EEPROM or flash sectors 0, 14 or 15. Commit nothing from `vendor/` or `swd/`, no PNGs. Any header with `<stdbool.h>` goes after UHSDR's headers.

## Checks

On the final commits: panelsim `check.py` all scenes pass (detached, waited with `timeout 590 tail --pid`); detached, `setsid -w nohup sh -c 'make -s -C firmware check test > $CLAUDE_JOB_DIR/tmp/uifinish-checks.log 2>&1' >/dev/null 2>&1 & echo $!`, waited in one call with `timeout 590 tail --pid=<pid> -f /dev/null; tail -3 $CLAUDE_JOB_DIR/tmp/uifinish-checks.log` (allow two waits). Write the checks line only from the finished log. A check still running at your budget's end is a gap: stop starting new work in time. Leave no process running.

## Report

`docs/reports/ui-finish.md`, at most 40 lines: each item with commits and tests, what still differs from the mockup, Next. Branch pushed in both repositories. Hand back at most 5 lines.

## Added by message (2 Dec 2026, about 03:33-03:52 UTC)

- Item 0, first (the owner: "I don't need freq any bigger. Its the rest of the lettering in the ui"; "If increasing the font fucks with the layout of 25% up top you can increase it"): small text 11 to 14 px and 10 to 13, matched to the mockup's ratio to the frequency, which stays its size; the top area may grow past rows 0-59. Budget raised to 60.
- The divider under the top area dropped (the owner: no line).
- The spectrum's share one value (1/3, 2/5, 1/2, 0, 1), default 1/3, if cheap; the key that steps it is a later keys job.
