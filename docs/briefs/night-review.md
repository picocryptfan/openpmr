# night-review: a correctness review of merges 21-25 (code only)

Agent: pmr171-dev, Opus xhigh (a review of code that touches the settings store, band state, the link's keys and a TX power factor). Call budget 40, hard: 30 for reading, 10 for the report. Read only. Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026): every finding with file:line and the inputs that make it fail; what you couldn't settle said so. Written 11 Dec 2026 by the coordinator.

## What to review
The code changed between merge 20 and merge 25: `git diff f648b00f..origin/master -- firmware pmr171 web tools` here (25 files) and `git -C uhsdr diff 4db98088..origin/pmr171` in the fork (12 files). Read the diffs first, then whatever code around them you need. Don't read the reports' conclusions before forming your own; you may read them after, to check a finding isn't already known.

## Look for, most serious first
1. Anything that could key the radio, change TX frequency, power or drive, or weaken TX range, TX lock, the SWR trip or another protection.
2. Anything that could lose or corrupt stored settings, channels or key slots, or print or keep key bytes.
3. Wrong band, frequency or mode after a tune, a band change, a restart or a CAT/link command; CAT behaviour a client (Hamlib, WSJT-X) wouldn't expect.
4. Link protocol mistakes: replies with the wrong seq, frames an older client would misread.
5. Tests that don't test what they claim.
Skip style. A finding needs a concrete failing case.

## Leave alone
Everything but your report: no code change. `uhsdr/` read only. No device, no build beyond what reading needs (none expected). Scratch under `$CLAUDE_JOB_DIR/tmp/nr-*`.

## Report
`docs/reports/night-review.md`, at most 40 lines: findings ranked, each with file:line, the failing case, and how sure you are; then what you checked and found sound, in a few lines. Commit and push branch `night-review`. Hand back at most 4 lines: the most serious first.
