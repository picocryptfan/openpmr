# mode-screens-3: the last lost text on FT8 and JS8, the mockup to match, the first ARM build

Agent: pmr171-dev, Opus high (code that runs on the radio). Call budget 30, hard: about 3 for reading, 14 for the code, tests and pictures, 7 for the checks, the last 6 for the report. Items in priority order. Written 2 Dec 2026 07:39 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left in the report, stop.

## Start

Worktree `/home/user/Work/pmr171-wt/mode-screens`, branch `mode-screens` in both repositories, carrying on from `mode-screens-2`, which stopped at its budget (main 0644984, fork d75734f3; both trunks already merged in). Read `docs/reports/mode-screens.md` (all of it) and Leave alone in `docs/briefs/mode-screens-2.md` first. Look only at the code the report's Next names.

## What to do (the coordinator's decisions on Next 1 and 2)

1. **The FT8 key bar** ("knob pick, A/B slot, sort, MENU hold: apps", about 325 px of 320): keep every word and every key; narrow the gaps between items on this bar until it fits. Only if the gap rule can't go that low, drop the colon after "hold" on the mode screens' bars and change `firmware/test/test_uimodes.c` lines 163 and 166 to match. The main view's bar stays as it is.
2. **JS8 free text wider than its pane:** the messages pane wraps a message onto the next rows at word breaks (a long word breaks at the pane's edge), so a message is never cut. Heard-list rows keep their fixed columns (SNR, offset, callsign) and show as much text as fits, ending in a visible clip mark (`>` if the font has no ellipsis); that clip is drawn on purpose and does not count as lost in the check. The selected row's full text shows wrapped where the messages pane shows the selected item, if the screen has such a place; if not, list it in Next. Host test for the wrap (word breaks, a word longer than the pane, an empty message) by name in the existing uimodes or JS8 test.
3. **The mockup:** move `vFt8` and `vJs8` in `docs/screen-mockup.html` to the radio's rows, strips (with the clock), key bars and the wrap/clip above, so the two stay the same. Docs in a commit of their own.
4. **The checks**, below.

## Checks

No merge check will run while you work; if you wait for one anyway, wait on its lock (`flock -w 590 ~/Work/pmr171-open-source/build/merge-check.lock true`), never on a `pgrep -f` pattern. One panelsim at a time, in the foreground. Then: panelsim `check.py` 25/25 scenes pass with no text lost; host tests by name while you work; `make -s -C firmware check test` once at the end, detached, with its exit status written to its log (`...; echo "rc=$?" >> log`), waited with `timeout 590 tail --pid`; one ARM build, `tools/build-uhsdr.sh firmware-pmr171-rx` (it waits on the build lock), the first compile of `scan-fix`'s and `modes-set`'s glue: if it fails to compile, fix it minimally and say so; then `tools/check-pmr171-layout.sh build/uhsdr/fw-i40h7-pmr171-rx.elf`. Write each checks line only from a finished log, with its exit status. Leave no process running.

## Report

Rewrite `docs/reports/mode-screens.md` to cover all three jobs, at most 30 lines: the cause, each item with commits and tests (by name, with counts), what the lost-text check caught, what still differs from the mockup, Next. Branch pushed in both repositories. Hand back at most 5 lines.
