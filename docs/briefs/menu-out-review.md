# menu-out-review: UHSDR's menu out of the image, reviewed before the merge

Agent: pmr171-dev, Opus xhigh (key, link and settings paths; the owner's saved settings). Call budget 40, hard: 34 for the review, 6 for the report. Review only: no code changes. Never guess: what you can't check, say is not known and what would settle it. Don't start panelsim or `make check test`: the coordinator runs them.

Worktree `/home/user/Work/pmr171-wt/menu-out`, branch `menu-out` (main 6077e3ab, code 34894985; fork 108d2787; base main 0646a4b4, fork 5f0570ab). Read `docs/reports/menu-out.md` and `docs/briefs/menu-out.md`, then the diffs by file and ranges: `git -C uhsdr diff 5f0570ab..108d2787 --stat` first, then the parts below; main `git diff 0646a4b4..34894985 -- firmware tools web`.

Review hardest:
1. Settings whose value code still reads but no table row sets (the report says not known for the 270 entries): find them by grep of the `ts.` and store fields each removed entry set; for each, whether today's saved value or default is what the owner's radio needs (TX-related, audio, DSP, calibration-adjacent first). Rank by harm.
2. Key paths: MENU short and hold, the knob press, every key `pmr171_uikeys_glue.c` routed to the menu; nothing that used to open the menu now does something else or nothing silently where the owner would expect a screen.
3. Link paths: MENU_READ and any link command that read or wrote the menu; the web's V1 aliases; the app's Settings page.
4. TX: no TX-flagged setting lost its TX flag or its policy check; TX Lock and the TX range defaults unchanged; every protection holds.
5. The generic (non-PMR-171) UHSDR build: does the menu removal stay inside PMR-171's build switches, so `build both` still compiles? Say what the code shows.
6. test_menuwalk's replaced check: does the new one cover the risk the old `tx_ids`/`action_ids` check covered?

Report `docs/reports/menu-out-review.md`, at most 30 lines: findings ranked by harm, each with file:line, the failure in concrete steps and the fix; a verdict (merge as is, fix first). Leave `STATUS.md`, `README.md`, `CHANGELOG.md` alone. No device, no `openocd`. Commit and push the report. Hand back at most 4 lines. Written 8 Dec 2026 by the coordinator.
