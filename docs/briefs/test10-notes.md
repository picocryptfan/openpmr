# test10-notes: draft the public text for 1.0-beta1-test.10

Agent: pmr171-dev, Sonnet (docs). Call budget 40, hard: 12 for reading, 20 for writing, 8 for checks and the report. Never guess (a hard rule since 8 Dec 2026): every claim in the text comes from `CHANGELOG.md`, `git log`, the reports or `STATUS.md`; what isn't recorded isn't claimed, and what wasn't tested on a radio is said to be not tested. Written 10 Dec 2026 by the coordinator.

## Why
The project's rule: every version on GitHub, test builds too, updates `README.md`'s what works, what doesn't, what isn't tested and known bugs, and `docs/public/facebook-post.md` (`docs/release-checklist.md` 8.0). test.10's main purpose: a tester's radio on test.9 drew current on HF with no power out; test.10 carries a change that may fix it, and testers are asked to measure it.

## Start
Worktree `/home/user/Work/pmr171-wt/test10-notes`, branch `test10-notes` (main only; leave `uhsdr/` alone). Read first, whole: `~/claude-guides/claude-style-guide/STYLE.md`. Then by search and ranges: `docs/release-checklist.md` § 8, `CHANGELOG.md` test.9's section (the form to follow), `README.md`, `docs/public/facebook-post.md` (its latest post), `docs/briefs/release-notes.md` (test.9's brief: the three links, word count), and `git log --oneline --merges v1.0-beta1-test.9..master`. For each merged job, the first lines of its report: `docs/reports/` `ptt-pa9.md`, `pa-panel.md`, `usb-control.md`, `cat-modes.md`, `dead-settings.md`, `keep-audit.md` (what doesn't work yet), `radio-check-1.md` (what was checked on a radio).

## What to write
1. `CHANGELOG.md`: a `1.0-beta1-test.10 - (date when published)` section on top, in test.9's form: the PA9 change on an HF key-up by the mic or paddle (as the newer stock firmware does; whether it fixes the current with no power out is not known yet), the PA key's Power step row, USB control without the on-radio prompt (Allow by default on USB only; other links keep the prompt; it survives a restart), every decoder chosen from a client, the mode fixes by CAT and the link, the first refusal reason kept, handset volume, CW practice (receive only), dBm display, Apps shown by use, PTT on RTS (off by default), the rows removed (Frequency font; the PA panel's Range and Drive) with why.
2. `docs/public/release-notes-test10.md` (new): the GitHub release text: what it brings, what it fixes, what works, what doesn't (from keep-audit: CW TX, FM with a sub-tone, hopping TX, VHF/UHF TX, the R/X and SPLIT keys, the CTCSS and USB audio panels), what isn't tested, known bugs, install and back to stock as the README says. A short "What to test" section for testers with a current meter and a wattmeter: on 40 m, Power step 25 on the PA key, key by the mic's PTT for 2-3 seconds, note supply current and watts; the same with TUNE; and keying by CAT. Nothing about TX outside the ham bands.
3. `README.md`: what works, what doesn't, what isn't tested, known bugs, brought up to test.10; the HF power warning stays until a tester reports power out.
4. `docs/public/facebook-post.md`: a short post (about 120-180 words) on top, with the three links at the bottom exactly as test.9's brief gives them; earlier posts stay below.

Name: OpenPMR. Canadian spelling, plain words, no hype, no legal commentary, no personal details (no tester named or quoted), no unit calibration values. Nothing is published: no tag, no release, no push to master.

## Leave alone
Code, `STATUS.md`, `uhsdr/`, `vendor/`, `swd/`. No device, no builds. Scratch under `$CLAUDE_JOB_DIR/tmp/t10n-*`.

## Checks
Every link in the new text resolves to a file in the repository or one of the three URLs (check repository paths with `ls`). Commit each item and push the branch. Report `docs/reports/test10-notes.md`, at most 15 lines: the files, anything the records didn't say. Hand back at most 4 lines.
