# ui-diffs-2: the rest of the main screen as the mockup

Agent: pmr171-dev, Opus high (code on the radio). Call budget 32, hard: about 4 for reading, 20 for code, tests and pictures, 3 for the checks, the last 5 for the report. Written 2 Dec 2026 01:55 UTC by the coordinator. Both repositories, no ARM builds (the coordinator builds the image), no device calls. `mode-band` works beside you on the band list's mode (`pmr171_uikeys_glue.c`'s band path, `firmware/uikeys`): leave those alone.

## Start

Keep committing on branch `ui-diffs` in both repositories, worktree `/home/user/Work/pmr171-wt/ui-diffs` (main b0ded17, fork 137a0f6c). Read `docs/reports/ui-diffs.md` first: its Left and Next are your plan. The owner wants the radio "exactly as you showed me in the artifact" (`docs/screen-mockup.html`).

## What to do

1. **The strip's PA text** in the mockup's form (level, then watts: "PA H 5 W"), from the radio's real power setting; `test_mainview` covers it.
2. **The step digit's underline:** the radio underlines the tuning step's digit in amber as the mockup does, moving with the step. A host test if `test_mainview` can see it, else the panelsim picture.
3. **The S-meter's "+40":** decided by the coordinator: the mockup's three labels touch, so the mockup drops "+40" and matches the radio's "+20 +60". Change the mockup only.
4. **The FT8 and decoder key bars** (`firmware/uimodes/uimodes.c` about 276 and 279, "MENU hold"): each label names what that key does in that view today, in the main bar's style. Where the mockup's bar names an action the key doesn't do (send, CQ, answer), list it with a rough cost; add no action that transmits.
5. **Pictures:** scenes for the spectrum-only and waterfall-only display choices in panelsim and `mockup-shot.js`, `compare.py` entries; look at both pictures for each and list what differs. Fix small differences; list the rest.

If the budget runs short, the order is 1, 2, 4, 3, 5.

## Leave alone

The store, `uhsdr_flash.c`, `MPU_Config`, the linker script, `firmware/txpolicy/`, the TX path, the JS8 and FT8 send code, `firmware/keys` timing, the long presses (a keys job waits on the owner), `ui_spectrum.c`'s drawing. Never the serial EEPROM or flash sectors 0, 14 or 15. Commit nothing from `vendor/` or `swd/`, no PNGs. Any header with `<stdbool.h>` goes after UHSDR's headers.

## Checks

Only the tests your change touches (`test_mainview`, the uimodes test if one exists, panelsim `check.py` detached and waited with `timeout 590 tail --pid`); the full suite runs in the coordinator's merge check. Your checks line quotes each finished run's own last line; a run not finished at hand-back is written "not finished". Leave no process running.

## Report

Add a part 2 to `docs/reports/ui-diffs.md` (at most 60 lines in all): each item with commits and tests, what still differs, Next. Branch `ui-diffs` pushed in both repositories. Hand back at most 5 lines.
