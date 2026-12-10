# queue-audit: which of STATUS.md's Queue items are done, which are open

Agent: pmr171-dev, Sonnet (docs against code). Call budget 35, hard: 25 for checking, 10 for the report. Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026): each verdict with its evidence (file:line, a commit, or a report line); what can't be told is said to be not known. Written 10 Dec 2026 by the coordinator.

## Why
`STATUS.md` § Queue (16 items) has entries written up to 9 Dec; some are done since (the 32 MHz PA range: done by tx-vu; the time zone row: done by settings-finish, `firmware/settings/settings.c:836`). The coordinator needs one current list.

## Start
Worktree `/home/user/Work/pmr171-wt/queue-audit`, branch `queue-audit` (main only). Read `STATUS.md` § Queue only (by its heading), then for each item search the code (`firmware/`, the fork at `uhsdr/mchf-eclipse/drivers/pmr171/`, `web/`, `app/`, `tools/`), `git log --oneline --grep` and `docs/reports/` for its evidence. `docs/findings.md` and `docs/roadmap.md` by search only.

## What to do
For each Queue item: done (with the commit or file:line that does it), partly done (what's left), open (no work found), or not known; one line each. For an open item that a job could do now with no device and nothing from the owner, say so. Don't change `STATUS.md`.

## Leave alone
Code, `uhsdr/`, `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`, `vendor/`, `swd/`. No device, no build. Scratch under `$CLAUDE_JOB_DIR/tmp/qa-*`.

## Report
`docs/reports/queue-audit.md`, at most 30 lines: a table (item's first words, verdict, evidence, a job now: yes or no). Commit and push branch `queue-audit`. Hand back at most 4 lines: the open items a job could do now.
