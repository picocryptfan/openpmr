# covers-2: covers' fixes checked, then the rest of the list and the check failing again

Agent: pmr171-dev, Opus high (code that runs on the radio). Call budget 30, hard: about 2 for reading, 4 for item 1, 14 for items 2-4, 5 for the checks, the last 5 for the report. Stop an item that grows past 6 calls and put it in Next. Written 2 Dec 2026 11:15 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left in the report, stop.

## Start

Worktree `/home/user/Work/pmr171-wt/covers`, branch `covers` in both repositories, carrying on from `docs/briefs/covers.md` (read its Leave alone) and `docs/reports/covers.md` (its Next is your list). No merge check is running now, so nothing waits on its lock; if `flock -w 590 ~/Work/pmr171-open-source/build/merge-check.lock true` ever times out, don't wait again: commit, push, hand back with the checks not run listed.

## What to do

1. **Check items 1 and 2** (fork 7a2a2af0): panelsim `check.py` all scenes, 0 new fork warnings; the step/S-label and start-up covers gone from its "text later covered" list; read main.png and startfail.png against the mockup (`node tools/mockup-shot.js`'s main scene): S label and step in place.
2. **The rest of the list:** vswr, the apps grid tile and key bar fills, linked "AF", each at its draw in `pmr171_uiapps_glue.c` (report Next 2).
3. **js8sel.png:** the selection on a row ending in "…" with the full text on the bottom line; change the turn count if not.
4. **`COVERED_FAILS = True`** once the list is empty; if covers remain, leave it False and name them in Next.

## Checks

Panelsim as above; the mockup render passes; one ARM build at the end, `tools/build-uhsdr.sh firmware-pmr171-rx` (it waits on the build lock, which another check may hold), with the free bytes from `tools/check-pmr171-layout.sh`; `make -s -C firmware check test` once. Run each in the foreground with a `timeout` under 590 s per call, or detached and waited with `timeout 590 tail --pid` in later calls; never hand back with one still running. Write each checks line only from a finished log.

## Report

Rewrite `docs/reports/covers.md` to cover both jobs, at most 30 lines: each item with commits, the covers before and after (counts and names), the pictures compared, free bytes, Next. Branch pushed in both repositories. Hand back at most 5 lines.
