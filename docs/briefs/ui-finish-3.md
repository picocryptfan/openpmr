# ui-finish-3: no break between spectrum and waterfall, no orange line

Agent: pmr171-dev, Opus high (code that runs on the radio). Call budget 32, hard: about 4 for reading, 16 for the code, tests and pictures, 6 for the checks, the last 6 for the report. Items in priority order. Written 2 Dec 2026 04:16 UTC by the coordinator. Both repositories, no ARM builds (the coordinator builds), no device calls. `keys-1b` works beside you on the keys, SET rows and the web app: leave those alone. Past about 150k tokens of context with work left: commit, push, write what's left in the report, stop.

## Start

Worktree `/home/user/Work/pmr171-wt/ui-finish-3`, branch `ui-finish-3` in both repositories (from `ui-finish-2`: main 54bcd6d, fork 74d47317). Read `docs/reports/ui-finish-2.md` (1b and Next) first.

## The owner (2 Dec 2026 about 04:05 UTC, looking at image R3)

"I don't like the break between the waterfall and spectrum. it looks better in the artifact. Also I'm not sure what that orange horizontal line is above spectrum. But it shouldn't be there."

Their R3 photo, local only (look, never copy or commit it): `/home/user/.claude/uploads/8d7d82b5-9f75-4cd0-9e47-6a4934651816/bd9a5e8a-image.jpg`. The coordinator sees in it: an orange line across nearly the full width at the top of the spectrum, just under the VFO line, raised and thicker for a short stretch at the passband marker (the shape of UHSDR's filter-width line); and a light grey band about 16 rows tall between the spectrum and the waterfall, holding the edge labels 14.054 and 14.102.

## What to do

1. **The orange line:** find what draws it on R3 (`build/flash/rx-1572de61-m5f8207e-r3.elf` in the coordinator's tree, fork 1572de61) although ui-finish-2 found the main view turning the filter-width line off: a config default, a redraw path that runs after the turn-off, or another function. Stop it on the PMR-171 and say what it was. A host or panelsim check that fails if it comes back, if cheap.
2. **The break:** ui-finish-2's Next 2: the graticule band gone on the PMR-171 main view (`graticule.h = 0`), the edge labels and the dB label placed as the mockup's `vMain` places them, redrawn after the scope so the trace doesn't wipe them; the rows go back to the spectrum and waterfall by the share constant. Pictures: main and split against the mockup.
3. **The checks** ui-finish-2 did not run (they cover its code too), and a look at every scene's `cmp_*.png` for anything cut or overlapping.
4. ui-finish-2's items 3 and 4 (TX triangle, fill-count scene, `spec` and `wf` pictures) if calls remain; else Next.

## Leave alone

The keys, their map, the scan, SET rows, the web app, `firmware/keys/`; the store and `uhsdr_flash.c`, `MPU_Config`, the linker script, start-up code, `firmware/txpolicy/`, the TX path. Never the serial EEPROM or flash sectors 0, 14 or 15. Commit nothing from `vendor/` or `swd/`, no PNGs, no photos. Any header with `<stdbool.h>` goes after UHSDR's headers. Scratch files go under `$CLAUDE_JOB_DIR/tmp/uif3-*`, not shared names.

## Checks

panelsim `check.py` all scenes pass (detached, waited with `timeout 590 tail --pid`); detached, `setsid -w nohup sh -c 'make -s -C firmware check test > $CLAUDE_JOB_DIR/tmp/uif3-checks.log 2>&1' >/dev/null 2>&1 & echo $!`, waited in one call with `timeout 590 tail --pid=<pid> -f /dev/null; tail -3 $CLAUDE_JOB_DIR/tmp/uif3-checks.log` (allow two waits). Write the checks line only from the finished log. Leave no process running.

## Report

`docs/reports/ui-finish-3.md`, at most 30 lines: what the line and the break were, each item with commits and tests, what still differs from the mockup, Next. Branch pushed in both repositories. Hand back at most 5 lines.
