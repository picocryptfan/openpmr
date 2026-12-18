# Brief: stable-plan (Written 2026-12-16 04:41 UTC)
Model Opus, effort xhigh. Budget about 35 calls. Docs only: no build, no radio.

## Goal
The owner (16 Dec 2026): "I want you to advise me for when we are ready for 1.0 stable release. What should be finished for that milestone." Write that advice: what 1.0 stable should mean for OpenPMR, what must be finished for it, where each item stands today with evidence, and what can wait until after 1.0.

## Read (sections, not whole files, where they are long)
- The purpose: `docs/project-rules.md`, `CLAUDE.md` (TX range and lock, sideband, other models, name). The project's aim: fully open firmware for the PMR-171 based on UHSDR, TX unlocked by default, the radio fully controllable from a world-class phone and laptop app, still flashable on the TBR-119 and Q900 later.
- `docs/release-1-roadmap.md` (the Beta 1 plan, After release, When), `docs/work-plan.md`, `STATUS.md` (Pick up here, Waiting on me, Queue only), the guides' `~/claude-guides/claude-working-guide/RELEASE.md` (the release process).
- Where TX, the meter, the tuner and the protections stand: `docs/reports/tx-plan.md` (master), and with `git show origin/<branch>:docs/reports/<name>.md`: `tuner-plan`, `power-watts`, `thermal-review`, `pa-safety`. Releases so far: `gh release list` (pre-releases 1.0-beta1-test.N). Open issues and pull requests: `gh issue list`, `gh pr list` (titles only; ours and the co-maintainer's).

## Write `docs/reports/stable-plan.md` (at most 80 lines)
1. What 1.0 stable should mean (a proposal in one short paragraph: who it is for, what they can rely on).
2. Must be finished for 1.0, grouped: TX and its protections; the power meter and power in watts; the tuner; receive and the modes; the apps and the link; updating and recovery (flash safety, never sectors 0, 14, 15 or the EEPROM); docs and the manual; testing (radio rows owed, testers beyond the owner, how long without a new fault). Each item: its state today (done and checked on the radio, done in a PR, in a job, not started) with where that is recorded. Never guess: what you can't check is written as not known.
3. Can wait until after 1.0, each with a one-line reason.
4. The order of work, and the radio sittings the owner is needed for.
5. Questions for the owner: numbered yes-or-no questions, each yes being your recommendation, with what happens if nothing is said.
No dates or durations you can't support; count what's left in jobs and radio sittings instead.

## Rules for this job
- Work only in your worktree `~/Work/pmr171-wt/stable-plan` on branch `stable-plan` (made from `origin/master` by `tools/wt-new.sh`). Commit identity `trashphyer <trashphyer@pm.me>` (already set). Plain one-line messages, no trailers. Push after each commit.
- Commit this brief first as `docs/briefs/stable-plan.md` (fill in Written WHEN with `date -u`). Push the report as it grows so a cut-off loses nothing.
- At the end: `git merge origin/master` (resolve nothing you do not own), push, and open a DRAFT pull request with `gh pr create --draft`. Never merge, approve or mark it ready.
- No TX, no radio, no builds. Never commit anything under `vendor/` or `swd/`. Public repository: no personal details, and nothing from the guides' private files beyond the release process in your own words.
- Reply to the coordinator in at most 15 lines: the result, branch, last commit, PR number, and the questions for the owner word for word.
