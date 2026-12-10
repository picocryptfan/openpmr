# chan-capacity-review: an independent review of the channel store's layout 3

Agent: pmr171-dev, Opus xhigh (a review of a store layout change: the user's channels on every radio). Call budget 40, hard: 22 for reading the diff and the store code, 12 for mutants and extra host tests, 6 for the report. Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026): each finding with a failure case (inputs and state, what goes wrong) and its source. Written 10 Dec 2026 by the coordinator.

## Why
`chan-capacity` (this branch: main 1ea7cb81..be3bb795, fork 9da4b82f..34fb1a50) moves every radio's channel store to a new layout 3 at its next copy, adds an all-or-nothing save of a record with its extension, and changes what a full store answers. A store bug loses a user's channels. Its job ran no mutants. Read the diff (`git diff 1ea7cb81..be3bb795`, `git -C uhsdr diff 9da4b82f..34fb1a50`) and the code it touches, not its report first: form your own view.

## What to check
1. **Power cuts**: at every write of `put_both`, the copy to layout 3, and the erase: after a cut at any point, the store opens with the channel either all old or all new, never a record without its extension or the reverse, and no other channel changes. Look for a CRC or length that covers less than it should, an entry type an older reader takes for something else, a copy that drops an entry kind.
2. **Old stores**: a layout 2 store with exts, full or not, opens and moves to layout 3 without losing a channel or an ext; a layout 3 store read by this build after a cut mid-copy; what an older build does with a layout 3 store (the job says: empty list, read only, nothing lost: check that it never writes or erases it).
3. **Answers**: CHAN_SET and the radio's own save answer NOT_STORED with nothing changed when they can't keep both; the client-facing text in `docs/protocol.md` matches.
4. **Mutants**: take out, one at a time, each check the new code adds (the CRC over both, the inline test, the full-store refusal, the layout number check, the fold at copy) and run `test_chanstore` (under `tools/capped.sh`, as the Makefile runs it): each must fail. A mutant that survives is a finding; add the missing test if it is small.

## Leave alone
Everything outside `firmware/chanstore/`, `firmware/test/` and this branch's report, except reading. No device, no flash write. Never write flash sectors 0, 14 or 15 or the serial EEPROM. Scratch under `$CLAUDE_JOB_DIR/tmp/ccr-*`; mutants only in scratch copies, never committed.

## Report
Add `## Review` to `docs/reports/chan-capacity.md`, at most 25 lines: each finding (severity, failure case, source), the mutants and which failed, any test added. Commit and push branch `chan-capacity`. Hand back at most 4 lines: findings first.
