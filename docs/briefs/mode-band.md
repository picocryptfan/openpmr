# mode-band: a band change picks the band's mode

Agent: pmr171-dev, Opus high (code on the radio, next to its band memory). Call budget 28, hard: about 5 for reading, 15 for code and tests, 3 for the checks, the last 5 for the plan and the report. Written 2 Dec 2026 01:55 UTC by the coordinator. Both repositories, no ARM builds (the coordinator builds the image), no device calls. `ui-diffs-2` works beside you on the main strip, the step underline, `uimodes.c`'s key bars and the mockup: leave those alone.

## Start

Worktree `/home/user/Work/pmr171-wt/mode-band`, branch `mode-band` in both repositories (from master and `pmr171`). Left undone by three jobs: `docs/briefs/rx-keys.md` item 3, `docs/reports/rx-keys.md` line 21.

## What to do

1. **The mode:** when the band list or a typed frequency moves to a band the operator hasn't used yet, the mode the stock picks there (`docs/stock-firmware.md`); where it says nothing, LSB below 10 MHz, USB above, FM on 2 m and 70 cm, AM on the air band. A mode the operator set on a band is kept for that band (UHSDR's band memory): say where that memory lives, when it's saved, and how "not used yet" is told apart, without changing the store's code. MODE's press list (id 553) is not consulted: a band's mode may be one the press list hides.
2. **Tests:** a host test in `test_uikeys.c` or beside it: 40 m gives LSB, 20 m USB, 2 m FM; a band set to CW, left and come back to, stays CW; a typed frequency in a new band takes that band's mode.
3. **Plan** in `docs/device-runs.md` under "Plan: mode-band": what the owner does after the next flash (the band list to 40 m, 20 m, 2 m; a mode changed and kept) and the `diag` read with it.

## Leave alone

The store and its format, `uhsdr_flash.c`, `MPU_Config`, the linker script, `firmware/txpolicy/`, the TX path, the JS8 and FT8 code, the MODE key and `firmware/keys` timing, the long presses. Never the serial EEPROM or flash sectors 0, 14 or 15. Commit nothing from `vendor/` or `swd/`, no PNGs. Any header with `<stdbool.h>` goes after UHSDR's headers.

## Checks

Only the tests your change touches (`test_uikeys`, the band and channel tests it reaches); the full suite runs in the coordinator's merge check. Your checks line quotes each finished run's own last line; a run not finished at hand-back is written "not finished". Leave no process running.

## Report

`docs/reports/mode-band.md`, at most 30 lines: each item with commits and tests, where the band memory lives, Next. Branch `mode-band` pushed in both repositories. Hand back at most 5 lines.
