# mode-screens-2: finish the mode screens (no text lost on any scene), then the tests and the first ARM build

Agent: pmr171-dev, Opus high (code that runs on the radio). Call budget 40, hard: about 4 for reading, 22 for the code, tests and pictures, 8 for the checks, the last 6 for the report. Items in priority order. Written 2 Dec 2026 07:17 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left in the report, stop.

## Start

Worktree `/home/user/Work/pmr171-wt/mode-screens`, branch `mode-screens` in both repositories, carrying on from the `mode-screens` job, which stopped at its budget (main 4324428, fork 215d5a59). Read `docs/reports/mode-screens.md` (all of it: the cause, what is done, the lost counts, Next) and the brief `docs/briefs/mode-screens.md` (the owner's words, their photos, Leave alone) first. Look only at the parts of the code the report names.

First, in one command: merge the local trunks into the branch, `git -C uhsdr merge --no-ff -m "Merge pmr171 into mode-screens" pmr171 && git merge --no-ff -m "Merge master into mode-screens" master` (they add `fonts-bank2`, the font tables moved to sectors 8-9, and `labels-over`, the spectrum's labels and the scan alert's frequency; a trial merge showed no conflicts). If a conflict appears anyway, stop and report it.

## What to do

1. **The counter per scene:** reset `pmr171_text_lost` as each scene starts (`sim_main.c`), so a scene counts only its own losses. Find the start-up's 7 (the startfail screen?): fix them if they are real losses, or say why they are not.
2. **The mode screens lose nothing:** text 4, ft8 4, js8 2 in the report. Fix each. The owner asked for the time on these screens ("you can't tell what mode your in or time or bandwidth etc."): the FT8 and JS8 strips keep a clock. To make room, drop "sort:" first, then shorten other parts (for example "E"/"O" for even/odd, fewer frequency digits), and move the mockup's `vFt8`/`vJs8` strips to match. Then look at the text, ft8 and js8 PNGs (`build/panelsim/` in this worktree) for overlaps, the QSO pane's amber smear and a key bar not drawn in full, and fix what you see.
3. **The apps-glue scenes** (apps 2, set 4, links 6, vswr 4, linked 3 above the start-up's 7): fix them, or list each in Next with its cause if it is large.
4. **The checks**, below.

## Leave alone

As in `docs/briefs/mode-screens.md`: the keys and their map, every press and hold; the main view and `firmware/mainview/`; `tools/fonts/` and `pmr171_font_tables.*`; the store and `uhsdr_flash.c`, `MPU_Config`, the linker script, start-up code, `firmware/txpolicy/`, the TX path and PTT. The blocky waterfall band is parked by the owner: change nothing there. Never the serial EEPROM or flash sectors 0, 14 or 15. Commit nothing from `vendor/` or `swd/`, no PNGs, no photos. Any header with `<stdbool.h>` goes after UHSDR's headers. A new glue call linked by panelsim gets its stub in `tools/panelsim/main/stubs.c`. Scratch files under `$CLAUDE_JOB_DIR/tmp/ms2-*`.

## Checks

No merge check will run while you work, so no wait is needed; if you want one anyway, wait on its lock (`flock -w 590 ~/Work/pmr171-open-source/build/merge-check.lock true`), never on a `pgrep -f` pattern. Run one panelsim at a time, in the foreground. Then: panelsim `check.py` 25/25 scenes pass with no text lost; host tests by name while you work; `make -s -C firmware check test` once at the end (detached, waited with `timeout 590 tail --pid`); one ARM build, `tools/build-uhsdr.sh firmware-pmr171-rx` (it waits on the build lock), the first compile of `scan-fix`'s and `modes-set`'s glue: if they fail to compile, fix it minimally and say so; then `tools/check-pmr171-layout.sh build/uhsdr/fw-i40h7-pmr171-rx.elf`. Write each checks line only from a finished log. Leave no process running.

## Report

Rewrite `docs/reports/mode-screens.md` to cover both jobs, at most 30 lines: the cause, each item with commits and tests (by name, with counts), what the lost-text check caught, what still differs from the mockup, Next. Branch pushed in both repositories. Hand back at most 5 lines.
