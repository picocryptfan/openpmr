# roadmap-2: the new roadmap, from 1.0-beta1-test.9 to the owner's "done"

Agent: pmr171-dev, Opus xhigh (design: the plan every later job is checked against). Call budget 50, hard: 25 for reading, 18 for writing, 7 for checks and the report. Read by search and ranges, never a whole long file; `STATUS.md` line 33 is over 100 KB: search it, never print it. Never guess (a hard rule since 8 Dec 2026): every item's state comes from a report, a doc or the code, with its source; what isn't known is said to be not known. Written 9 Dec 2026 by the coordinator.

## Why
The owner, 9 Dec 2026: "Work on our new roadmap after this release", then "No you can start it now". The goals, in the owner's words, are in `CLAUDE.md` (what it's for, done, control): every plan is checked against them. `docs/roadmap.md` and `docs/release-1-roadmap.md` are older; much has landed or changed since (TX makes RF on HF, power steps 1-25, channels in steps, DMR's first layers, the legacy purge, the stock sitting plan).

## Start
Worktree `/home/user/Work/pmr171-wt/roadmap-2`, branch `roadmap-2` (main only). Read first, whole: `~/claude-guides/claude-style-guide/STYLE.md` (the repository is public). Then by search and ranges: `CLAUDE.md`; `docs/coverage.md` (the owner's done list); `docs/roadmap.md` and `docs/release-1-roadmap.md` (what's done and left); `STATUS.md` § Waiting on me, § Decisions in force, § Parked, § Queue, and line 33's newest 9 Dec entries (search "9 Dec"); `docs/hardware-unknowns.md`; `docs/dmr-design.md` (its jobs); `docs/legacy-purge-plan.md` (jobs left); `docs/public/release-notes-test9.md` § Known bugs, § What doesn't work yet, § What isn't tested; the reports with open items: `docs/reports/rf-pa.md` on branch `rf-pa` (`git show rf-pa:docs/reports/rf-pa.md`, § 4), `docs/reports/tx-selftest-9dec.md`, `tx-vu-4.md`, `tx-review-7.md` and `tx-review-8.md` (should-fixes left), `chan-steps-review.md` (note 5), `docs/stock-sitting.md` on branch `stock-sit`.

## What to write
`docs/roadmap-draft.md`, at most 150 lines, for the owner to change before anything starts:
1. **Where it stands**: five to ten lines, what works on the radio, what's built and not yet tried, what's broken, each with its source.
2. **Milestones** from here to 1.0 and then to "done", in order of value to the owner's goals. Each item: what, why (which goal or which bug), what's known and not known, what it depends on (a stock sitting, the owner at the radio, a TX OK, another item), rough size in agent jobs and device sittings (from how long like jobs took in the reports; say "not known" where none compares), and the risk. TX power on HF and VHF/UHF TX first if the records support it; DMR, the app (phone and laptop control), the coverage list's gaps, the review items left, the legacy purge, the hardware unknowns.
3. **What needs the owner**: each decision or sitting, with a recommendation.
4. **Open questions** the records can't answer.
Leave out every item in `STATUS.md` § Parked (the owner raises those, nobody else). Nothing about TX outside the ham bands (the owner, 9 Dec 2026). Plain words, Canadian spelling, no hype, no legal commentary, no personal details, no unit calibration values.

## Leave alone
Code, `uhsdr/`, `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`, `docs/roadmap.md` (it's replaced only once the owner approves). No device, no builds. Scratch under `$CLAUDE_JOB_DIR/tmp/rm2-*`.

## Checks
Every source the draft cites exists (`ls`, or `git show` for a branch). Commit and push the branch. Report `docs/reports/roadmap-2.md`, at most 12 lines: what the draft covers, what it left out and why, the open questions. Hand back at most 4 lines.
