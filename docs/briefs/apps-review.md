# apps-review: A-CALL, RADIO, MUSIC and the 16-bit settings rows before they go to master

Agent: pmr171-dev, Opus xhigh (A-CALL transmits; RADIO and MUSIC share the bus and the audio routes with the TX switching; the settings core changed). Call budget 45, hard: 38 for the review, 7 for the report. Review only: no code changes. Never guess (a hard rule since 8 Dec 2026). Written 9 Dec 2026 00:20 UTC by the coordinator.

## Read

Worktree `/home/user/Work/pmr171-wt/apps-fix`, branch `apps-fix` (main 133b3f86, fork 354fc286), read only: `git diff 297a417d HEAD -- firmware tools web` and `git -C uhsdr diff 09f524e1 HEAD`. Reports: `docs/reports/acall.md`, `apps-join.md`, `acall-2.md`, `apps-fix.md`, `git show origin/fmapp:docs/reports/fmapp.md`, `git show origin/music:docs/reports/music.md`. By search and ranges.

## Review hardest

1. A-CALL: every send goes through the TX policy check and the TEXT sender, never around them; every end (any key, PTT, a trip, the TX timer, a mode or band change, leaving) unkeys; nothing repeats after a refusal; fields can't overflow the send buffer.
2. RADIO and MUSIC: a PTT or any TX request ends them before the key-up's expander writes; their bus traffic never interleaves with the TX switch's; a failed FM or route write can't leave the TX path half switched.
3. The 16-bit rows: every holder widened (settings, uiapps, menuwalk, glue, link item ids, the web app); store ids unique (814-815 and 675-813 and every other); nothing that saved before stops saving.
4. Bank 1: 73,684 B free against the 65,536 B floor: anything that grows it unexpectedly.
5. TX Lock's and the TX range's defaults unchanged; every TX check and protection holds.

## Report

`docs/reports/apps-review.md`, at most 35 lines: findings ranked by harm with file:line, the failure in steps and the fix; a verdict (merge, fix first, or redesign). Commit on `apps-fix` and push. No device, no builds. Hand back at most 4 lines.
