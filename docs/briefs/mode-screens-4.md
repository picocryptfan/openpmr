# mode-screens-4: a readable FT8 key bar, the JS8 selected row in full, the mockup to match

Agent: pmr171-dev, Opus high (code that runs on the radio). Call budget 25, hard: about 3 for reading, 10 for the code, tests and pictures, 6 for the checks, the last 6 for the report. Items in priority order. Written 2 Dec 2026 07:55 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left in the report, stop.

## Start

Worktree `/home/user/Work/pmr171-wt/mode-screens`, branch `mode-screens` in both repositories, carrying on from `mode-screens-3` (main cdcd028, fork 57ec5ef2). Read `docs/reports/mode-screens.md` and Leave alone in `docs/briefs/mode-screens-2.md` first; then `bar_end()`/`bar_draw()` in `pmr171_uimodes_glue.c` (about lines 138-170), the bottom line in `pmr171_js8_ui.c` (about line 271) and the mockup's `drawBar`, `vFt8` and `vJs8`.

## What to do (the coordinator's decisions)

1. **The FT8 key bar reads as four items:** at a 1 px gap it runs together ("sortMENU"). Every gap between items at least 4 px; the space between a key and its action may go down to 2 px (the colours already split them); every word kept. If that still doesn't fit 320 px, write "hold apps" without the colon on the mode screens' bars only and change `firmware/test/test_uimodes.c` lines 163 and 166 to match. The same rule in the mockup's `drawBar`. Check every mode screen's bar in its PNG.
2. **The JS8 selected row in full:** when the selected heard row is clipped, the bottom line (where "Sends from the phone or laptop" is) shows that row's full text instead; the hint comes back when the selection fits. If the full text is longer than the bottom line, it ends in "…" there and you say so in Next. Host test by name if the choice is made in testable code.
3. **The mockup:** move `vFt8` and `vJs8` in `docs/screen-mockup.html` to the radio's layout (the 216 px list panes, the strips with the clock and no "sort", the wrap and "…" clip, items 1 and 2), so the two stay the same. Docs in a commit of their own.
4. **The checks**, below.

## Checks

No merge check will run while you work. One panelsim at a time, in the foreground. Then: panelsim `check.py` 25/25 scenes pass with no text lost; host tests by name (test_uimodes, and the JS8 one if touched); `make -s -C firmware check test` once at the end, detached, with `echo "rc=$?" >> log`, waited with `timeout 590 tail --pid`; one ARM build, `tools/build-uhsdr.sh firmware-pmr171-rx`, then `tools/check-pmr171-layout.sh build/uhsdr/fw-i40h7-pmr171-rx.elf`. Write each checks line only from a finished log, with its exit status. Leave no process running.

## Report

Rewrite `docs/reports/mode-screens.md` to cover all four jobs in at most 30 lines (it is 37 now): the cause, each item with commits and tests (by name, with counts), what the lost-text check caught, what still differs from the mockup, Next. Branch pushed in both repositories. Hand back at most 5 lines.
