# freedv-screen: FreeDV on the radio as the mockup shows it (Modes list, its screen, its settings); two JS8 loose ends

Agent: pmr171-dev, Opus high (code that runs on the radio). Call budget 40, hard: about 6 for reading, 20 for the code, tests and pictures, 7 for the checks, the last 7 for the report. Items in priority order. Written 2 Dec 2026 08:59 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left in the report, stop.

## Start

Worktree `/home/user/Work/pmr171-wt/freedv-screen`, branch `freedv-screen` in both repositories (main 6bc9505: the freedv-mockup merge, its merge check running; fork 68a99458: image X's). Read first: `docs/reports/freedv-mockup.md` (what the mockup shows, its Next); in `docs/screen-mockup.html` `vFdv()`, `MFDV`, `FDVK`, `BAR.fdv`, and where FreeDV joins `MODES`/`MPOP`/`HOMEOF`; `docs/reports/mode-screens.md` (the rows at 14 px, the strip, the key bar's spacing, Next); on the radio's side the decoder screen in `pmr171_uimodes_glue.c` (your model for the layout), the Modes list in `pmr171_modekey_glue.c` and `pmr171_uikeys_glue.c` (`UK_MODES`, `mode_row`), and how UHSDR runs FreeDV (`drivers/freedv/`, `ts.dvmode`/`ts.digital_mode`, sync, SNR, BER, the text channel callback). Mockup pictures: `timeout 200 node tools/mockup-shot.js $CLAUDE_JOB_DIR/tmp/fs-mock` (scenes mockup_fdv, _fdvns, _fdvtx, _fdvset, _modes).

## Why

The owner builds the radio exactly as the mockup shows it, and "freedv, js8call and ft8 full functionality" is on their list (`docs/roadmap.md` line 10). FreeDV 1600 and 700D are already in the image (`docs/coverage.md` line 41) but have no screen of their own.

## What to do

1. **The Modes list**: FreeDV after FM, so MODE's press steps LSB, USB, CW, AM, FM, FreeDV, RTTY, PSK31, FT8, JS8 as the mockup's list does; its tick (on MODE) kept in the store as the other modes' are, if the store's mode mask has room (say if it hasn't, change nothing in the store's layout). Its home screen is item 2's. ▶ on its row opens item 3's settings, as the CW keyer's does.
2. **The FreeDV screen** as `vFdv`: the strip (VFO, "FreeDV", the submode in amber, SYNC green / "no sync" dim / TX red, the clock right), big frequency, S label, waterfall band, the status line (SNR, BER, submode; dim with no sync; "TX  700D  mic" when sending), the heard list from the text channel (time, callsign, SNR; newest on top; ▲▼ scrolls it), the latest text message wrapped under it, the key bar "knob tune  ▲▼ scroll  MENU hold: apps". Values come from UHSDR's FreeDV state; a value it doesn't give, say so and draw what it does. panelsim scenes for sync, no sync and sending, checked against the mockup's PNGs: name, for each, what in it shows its state.
3. **FreeDV's settings** as `MFDV`: Submode (1600, 700D; 700E only if UHSDR's codec2 has it built: say which), Squelch, Squelch level (-2 to 10 dB), Text sent (from the phone or laptop), Clip. Each wired to the UHSDR setting that does it, where one exists; list any row with no setting behind it yet.
4. **JS8 loose ends** (mode-screens Next 1 and 3): a panelsim scene with the selection on a clipped JS8 row (the bottom line shows its full text); check whether a list redraw replaces a glue message on the bottom line, and fix it if so.

## Leave alone

Every other press and hold (the owner: no more hold changes); the main view; `tools/fonts/` and `pmr171_font_tables.*`; the store's layout and `uhsdr_flash.c`, `MPU_Config`, the linker script, start-up code, `firmware/txpolicy/`, the TX path and PTT (FreeDV's sending state is drawn, never started by your code or tests). Never the serial EEPROM or flash sectors 0, 14 or 15. Commit nothing from `vendor/` or `swd/`, no PNGs, no photos. Any header with `<stdbool.h>` goes after UHSDR's headers. If a new glue call is linked by panelsim, add its stub to `tools/panelsim/main/stubs.c`. If the mockup and the radio can't match (a row that doesn't fit), change the mockup to the radio's and render it (`tools/mockup-shot.js`: rc 0). Scratch files under `$CLAUDE_JOB_DIR/tmp/fs-*`.

## Checks

A merge check may be running: before panelsim, the full host tests or the ARM build, wait for it in the same command (`flock -w 590 ~/Work/pmr171-open-source/build/merge-check.lock true`). Then: panelsim `check.py` all scenes pass; host tests by name while you work, `make -s -C firmware check test` once at the end (detached, waited with `timeout 590 tail --pid`); one ARM build of each image the change reaches, `tools/build-uhsdr.sh firmware-pmr171-rx` and `firmware-pmr171` (they wait on the build lock), each with its layout line. Write each checks line only from a finished log. Leave no process running.

## Report

`docs/reports/freedv-screen.md`, at most 30 lines: each item with commits and tests (by name, with counts), what each FreeDV scene shows, the values UHSDR doesn't give, settings rows with nothing behind them, the images' free bytes, what still differs from the mockup, Next. Branch pushed in both repositories. Hand back at most 5 lines.
