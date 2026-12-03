# release-checklist: Beta 1's release steps with our commands, and the source archive script

Agent: pmr171-dev, Sonnet (docs and a small script). Call budget 24, hard: about 7 for reading, 6 for the checklist, 6 for the script and its test, the last 5 for the report. Written 3 Dec 2026 03:36 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop. An Opus review follows this job.

## Start

Worktree `/home/user/Work/pmr171-wt/release-checklist`, branch `release-checklist` (main only), from master a733699. Read `~/claude-guides/claude-working-guide/RELEASE.md` §2 to §8 (lines 14-69); `docs/release-1-roadmap.md` lines 40-50 (phases E to G) and 70-75 (after release); `docs/test-record.md`'s top section (how a row is run); `docs/working.md` (search "build", "merge check", "tag"). Search, don't read whole files: `tools/build-uhsdr.sh`'s header and its outputs (which file is the stick image, `FW-NEW.bin`, and its size limit: search `docs/reports/usb-update.md` for "1,703,936"), `tools/merge-check.sh`'s steps.

## What to do

1. **`docs/release-checklist.md`:** RELEASE.md's steps made concrete for this project, in order, each a checkbox with the exact command or the person who does it: the candidate from tagged commits in both repositories (a tag needs the owner's word: a step for that), the merge check on those commits, the stick image built twice and its two SHA-256 compared (the same bytes, or the step fails), its size under the limit that keeps sectors 14 and 15 safe, the must-pass rows of `docs/test-record.md` on that exact file, the source archives, the release notes (each feature marked tried on the radio or not yet, the known issues, the way back to stock), and after release the daily update steps from the roadmap. Nothing goes public without the owner's word: say so at each public step.
2. **`tools/source-archive.sh REF_MAIN REF_FORK OUTDIR`:** `git archive` of this repository at REF_MAIN and of the fork at REF_FORK into OUTDIR (outside every repository), as `.tar.gz` named with the short hashes, plus a `SHA256SUMS` file for them; it refuses if OUTDIR is inside a repository, and never includes `vendor/`, `swd/` or anything gitignored (`git archive` already leaves those out: check the archive's file list for them). Test it once on master and the fork's `pmr171` into `$CLAUDE_JOB_DIR/tmp/rc-out`, list the archive sizes and that no `vendor/` or `swd/` path is in either, then delete the output.

## Leave alone

Every file but the two above, this job's report and a one-line pointer to the checklist in `docs/release-1-roadmap.md`'s phase E row. No builds (the build lock is held by the coordinator's merge check), no device, no tags, no pushes but this branch. Another job, tuner-3, works in `firmware/` and `web/`. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch files under `$CLAUDE_JOB_DIR/tmp/rc-*`.

## Report

`docs/reports/release-checklist.md`, at most 12 lines: the checklist's sections (counts of steps), the script's test result (sizes, no `vendor/` or `swd/`), steps that need a tool not yet written, anything in RELEASE.md left out and why. Commit and push (`git push -u origin release-checklist`). Hand back at most 4 lines.
