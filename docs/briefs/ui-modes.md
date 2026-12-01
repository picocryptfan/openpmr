# ui-modes: the mockup's text and FT8 home screens on our decoders

Agent: pmr171-dev, Opus high (code that runs on the radio). Call budget 52, hard (room for the checks run): about 8 for reading, 22 for code, tests and pictures, 5 for builds, the last 7 for the plan, docs and the report. Items are in priority order: if calls run short, the last ones go undone. Written 1 Dec 2026 02:50 UTC by the coordinator; check it against `docs/reports/ui-keys.md` and `docs/reports/ui-apps.md` before starting. Building lane, both repositories. Last of four UI jobs (`docs/briefs/main-view.md` § After).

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
4. **Pictures:** each screen with real decoder output from the host tests' recordings, the mockup's and ours side by side as in `main-view`, every difference listed.
5. **Image I:** `tools/build-uhsdr.sh firmware-pmr171-rx`, copied to `build/flash/rx-<fork short sha>-m<main short sha>-modes.elf` in the main checkout, and a plan in `docs/device-runs.md`: the owner tunes a CW, an RTTY and an FT8 frequency and watches the screens fill, each flash with their OK in the thread.
6. **Report** `docs/reports/ui-modes.md`, at most 40 lines: each item with its commits and tests, the picture paths and differences, the warnings, the image, Next.

## Leave alone

No device calls. No TX path, `firmware/txpolicy/`, `firmware/expander/`, the band path. Never write the serial EEPROM or flash sectors 0, 14 or 15. Commit nothing from `vendor/` or `swd/`.

## Checks

On the final commits, one run: `setsid nohup tools/job-checks.sh . >/dev/null 2>&1 & echo $!`, then wait on that pid in one call (`timeout 590 tail --pid=<pid> -f /dev/null; cat build/job-checks.txt`, again if it is still running). It runs `make -C firmware check test`, the panelsim check, the SWD tests, and `firmware-pmr171` then `firmware-pmr171-rx`, each build waiting its turn. If its builds are still queued after two waits, hand back with the pid and `build/job-checks.txt`; the coordinator finishes them. Warnings within `tools/warnings-baseline`, or the report names each new one; the layout, EEPROM, pin and bool-order checks pass.

## Done when

Branch `ui-modes` is pushed in both repositories with the checks passing, and image I is in `build/flash/` (the worktrees and base commits are in the start message). Hand back at most 8 lines.
