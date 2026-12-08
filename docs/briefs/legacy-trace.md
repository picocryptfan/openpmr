# legacy-trace: what the last purge jobs need (read only)

Agent: pmr171-dev, Opus high, read only: no code change, no build, no radio. Call budget 35, hard: 27 for reading, 8 for the plan and the report. Written 8 Dec 2026 01:22 UTC by the coordinator. Past about 150k tokens of context: commit, push, write what's left and stop.

Worktree `/home/user/Work/pmr171-wt/legacy-trace`, branch `legacy-trace` (main ab772995: the purge so far, jobs 1, 2 and 4 done). Read `docs/legacy-purge-plan.md` § 3 jobs 5-8 and rows N1, H3, D4, D7 in § 1, and `docs/reports/legacy-layouts.md`, by grep.

1. H3, the temperature path (job 6, high risk: the PA temperature protection must hold): trace where the PA temperature is read, converted, filtered and checked, which UHSDR code does it, who reads the result (txprotect, the screen, CAT, the app), and what a move to our own code would take. The steps of the move, each with its test, for a later job with an xhigh review.
2. N1, UHSDR's menu (job 5): list every setting the PMR-171 still reaches only through UHSDR's menu (not yet a row in our Settings app, `docs/settings-app.md`), grouped as the Settings app groups them, with its store id. Then the job sequence that moves the rest and takes the menu out.
3. D7, the scope and waterfall drawing: what our own renderer would replace (functions, what they read, how often they run, the panel bus they share), and a job sequence for it.
4. D4, fonts: which old font tables and calls are left once N1 and D7 are done.

Write `docs/legacy-purge-next.md`, at most 70 lines, with the four parts and one job line each (what, files, tests, on the radio). Report `docs/reports/legacy-trace.md`, at most 8 lines. Commit and push. Hand back at most 4 lines.
