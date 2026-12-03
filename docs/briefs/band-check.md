# band-check: make panelsim's covered-text check strict again for band draws

Agent: pmr171-dev, Opus high (a check that guards every image). Call budget 22, hard: about 3 for reading, 10 for item 1, 4 for item 2, the last 5 for the checks and report. Written 3 Dec 2026 16:58 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/band-check`, branch `band-check` in main and the fork, both from `set-hang`'s heads (main 6f8cfc1e, fork ad5b497a). Read whole: `docs/reports/frame-diff.md` (its Next is your plan) and the band rule in `git show 6e661087 -- tools/panelsim/check.py`. `tools/panelsim/README.md` by section.

## What to do

1. **Tighten the band rule** as frame-diff's Next 1 says: while a band is open, `sim_main.c` records each print's box pixels as drawn into the band (a new record type; add it to the README's record format); at the band's window end, `check.py` fails "band sent other pixels for text ..." unless the box holds exactly those pixels. A print outside a band keeps today's rule. Test with frame-diff's four cases (a band that erases a text, sends other pixels, sends old pixels after a new print, and a narrow window): the first three must now fail, and every real scene must still pass.
2. **Text boxes for apps and SET:** `blend` boxes (or whatever box kind fits) for each apps tile's label and each SET row's text in their manifests, so erased text fails there too.

## Leave alone

Every firmware source file except panelsim's own (`tools/panelsim/`); if a scene fails because a draw is wrong, stop and report it rather than fixing the draw. No device. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch under `$CLAUDE_JOB_DIR/tmp/bc-*`, never `/tmp`. Stop every run you start, and check it's gone.

## Checks

panelsim on every scene (41 of 41 to pass, end frames unchanged from `set-hang`'s), the four negative cases kept as a test the check runs, `make -s -C firmware check`. No firmware builds. Commit and push each step (`git push -q -u origin band-check` the first time).

## Report

`docs/reports/band-check.md`, at most 15 lines: what the rule checks now, the negative cases and their results, the scene count, Next. Commit it alone. Push. Hand back at most 4 lines.
