# menu-out-review-2: menu-out's fixes 1-5, before the merge

Agent: pmr171-dev, Opus xhigh (settings that feed TX and receive, key routing, the region). Call budget 40, hard: 34 for the review, 6 for the report. Review only: no code changes. Never guess: what you can't check, say is not known and what would settle it. Don't start panelsim or `make check test`.

Worktree `/home/user/Work/pmr171-wt/menu-out`, branch `menu-out` (main 88c207c3, code 7a35e5d8; fork b79413a6). The first review (`docs/reports/menu-out-review.md`, at main 9bcd90aa, fork 108d2787) covered the removal; read it and `docs/reports/menu-out.md` "Fix" to "Fix 5", then the fix diffs by file and ranges: `git -C uhsdr diff 108d2787..b79413a6`, `git diff 9bcd90aa..7a35e5d8 -- firmware tools web`.

Review hardest:
1. Every new row's setter: it changes only its own store field and bits, calls UHSDR's own update where the menu did, and its range and default match what UHSDR's menu had (or the report says why not). Rows that affect TX carry the TX flag and go through the policy.
2. HELD (SWR sensor null, coupling factors, PA bias): truly unreachable from the panel and the link now.
3. BAND_REGION following our region: no path where UHSDR's band lookup and our TX policy disagree about what may key up; field 431 overwritten at the next save is harmless.
4. The broadcast FM, CW beacon and Koch rows: the beacon keys up, so it goes through the TX policy, TX Lock and every protection; FM receive only.
5. The key routing behind promptmenu/promptnone (uikeys_glue.c:768): a link prompt can't be answered or dismissed by a key it shouldn't take.
6. The rows check's lists (INTERNAL, NOT_READ, HELD): any entry misfiled, by a grep of its readers.

Report `docs/reports/menu-out-review-2.md`, at most 30 lines: findings ranked by harm, each with file:line, the failure in concrete steps and the fix; a verdict (merge as is, fix first). Leave `STATUS.md`, `README.md`, `CHANGELOG.md` alone. No device, no `openocd`. Commit and push the report. Hand back at most 4 lines. Written 8 Dec 2026 by the coordinator.
