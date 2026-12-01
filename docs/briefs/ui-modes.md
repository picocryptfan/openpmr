# ui-modes: the mockup's text and FT8 home screens on our decoders

Agent: pmr171-dev, Opus high (code that runs on the radio). Call budget 46, hard: about 8 for reading, 24 for code and tests, 4 for the checks, the last 6 for the plan, docs and the report; pictures only if calls are left. Items are in priority order: if calls run short, the last ones go undone. Written 1 Dec 2026 02:50 UTC, brought up to date 20:50 UTC, by the coordinator; check it against `docs/reports/ui-keys.md` and `docs/reports/ui-apps.md` before starting. Both repositories, no builds: the coordinator builds the image. Draw in P171 Mono at `fonts-2`'s sizes (`pmr171_font.h`); leave `ui_lcd_hy28.c` and the panel DMA alone. Last of four UI jobs (`docs/briefs/main-view.md` § After).

## Why

The owner, 1 Dec 2026, on the mockup (`docs/screen-mockup.html`): "I want it exactly as you showed me in the artifact. We will test from there". In the mockup the mode picks the home screen: CW, RTTY and PSK31 open the text screen, FT8 its own.

## Read only

- `docs/screen-mockup.html`, by name: `MODES`, `HOMEOF`, `setMode`, `vDec`, `DECK`, `DEC`, `STATS`, `vFt`, `FTK`, `FTD`.
- `docs/reports/ui-keys.md` (the key table by screen), `decoders-glue.md`, `decoders-verify.md`, `ft8-rx.md`, `ft8-fixes.md`, `cw-text.md`, `cw-cat.md`.
- In the fork, by function: where the decoders' text and FT8's decodes come out, and the `ui-keys` screen table.

## What to do

1. **Home by mode:** `HOMEOF` on the radio: changing mode opens that mode's home screen, the others keep the main view, hold MENU goes back as in the mockup.
2. **Text screen:** `vDec` and `DECK` on the decoders' real output for CW, RTTY and PSK31: the scrolling text, the stats line (`STATS`: speed, SNR, squelch, from what the decoders report; a figure they don't give is left off, not made up), the small spectrum. Sending text transmits, so in this receive-only image its keys do nothing and the key line says so.
3. **FT8 screen:** `vFt` and `FTK` on `ft8-rx`'s decodes: the slot timer from the clock, the decode list with SNR, offset and message, the selected line. Calling and answering transmit: as in item 2.
4. **Pictures** (last, only if calls are left): each screen with real decoder output from the host tests' recordings, the mockup's and ours side by side as in `main-view`, every difference listed.
5. **Plan** in `docs/device-runs.md` (the coordinator builds the image): the owner tunes a CW, an RTTY and an FT8 frequency and watches the screens fill, each flash with their OK in the thread.
6. **Report** `docs/reports/ui-modes.md`, at most 40 lines: each item with its commits and tests, the picture paths and differences, Next.

## Leave alone

No device calls. No TX path, `firmware/txpolicy/`, `firmware/expander/`, the band path. Never write the serial EEPROM or flash sectors 0, 14 or 15. Commit nothing from `vendor/` or `swd/`.

## Checks

On the final commits, by hand, detached (the store test alone takes about 6 minutes): `setsid -w nohup sh -c 'make -s -C firmware check test > $CLAUDE_JOB_DIR/tmp/modes-checks.log 2>&1' >/dev/null 2>&1 & echo $!`, then in one call `timeout 590 tail --pid=<pid> -f /dev/null; tail -3 $CLAUDE_JOB_DIR/tmp/modes-checks.log`; and `~/Work/.venv/bin/python -I tools/panelsim/check.py | tail -3`. Both pass. No builds and no `job-checks.sh`: the coordinator runs the builds and the warnings, layout, EEPROM, pin and bool-order checks once on the merge.

## Done when

Branch `ui-modes` is pushed in both repositories with those checks passing (the worktrees and base commits are in the start message). Hand back at most 8 lines.
