# store-v3-review: an independent review of the combined store (CHS2) before it goes on the radio

Agent: pmr171-dev, Opus xhigh (review of code that holds every user's settings, keys and channels). Call budget 45, hard: 35 for reading and tracing, 10 for the report. Read only: no code change, no build, no device. Past about 150k tokens of context with work left: write what you have and what's left, commit, push, stop. Never guess (a hard rule since 8 Dec 2026): every finding with file:line and the input or power-cut point that shows it; what you couldn't settle is said to be not known. Never print, copy or keep key slot bytes. Written 11 Dec 2026 by the coordinator.

## Why
Branch `store-v3-fix-2` (main 6f8c7ac3, fork `store-v3-2` 5fc062ac) brings store-v2's combined store onto master's channel layout 3 and adds the migration (R1), a new ext reserve rule, TX refusal reason 17 (`TXR_STORE`), the HELLO_ACK CHS2 bit and the Reset store row. store-v2 had three reviews on its 7 Dec base; what is new since, and the merge itself, have had none. After this review comes a radio run of the migration, then a test release; a fault here loses users' settings, keys or channels, or blocks TX wrongly.

## Start
Worktrees `/home/user/Work/pmr171-wt/store-v3-review` and its `uhsdr/` (branch `store-v3-review`, main only for your report). The diffs: `git diff fa938dc4 HEAD` here and `git -C uhsdr diff 08566dd3 HEAD` in the fork. Read first `docs/reports/store-v3.md` (all sections), `docs/flash-design.md` § 3-4, and the three store-v2 reviews' findings (`git show origin/store-v2:docs/reports/store-v2-review.md`, `-review-2.md`, `-review-3.md`). Then the code by search: `firmware/chanstore/chs2.[ch]`, the migration, `uhsdr_flash.c`'s wrappers and guard, `pmr171_flash_guard.h`, `TXR_STORE` and every place that refuses TX for the store, the HELLO_ACK bit, Reset store's action, and `tools/swd/run.py` store-check's CHS2 reader.

## What to check
1. **Migration and power cuts**: from a settings page (10 or 11) plus a CHS1 store of layout 2 or 3 (chan+ext entries included), at every write: does a cut leave the old stores whole and the next boot start over? Can any order of boots lose a setting, key or channel, or migrate twice? The 0x82 base opened read only. A downgrade to master's build reading CHS2.
2. **The store in use**: the log, copy and erase; the new reserve rule (can the store still fill so every save is refused? can a valid save be refused?); a torn entry of each new kind; the 4- and 5-word chan+ext entries.
3. **Writes only where allowed**: nothing ever writes 0, 10, 11, 14, 15 or the serial EEPROM; the guard's bounds; Reset store erases only the store and only after its confirm.
4. **TX**: when `TXR_STORE` refuses a key-up, and whether it can refuse wrongly (a healthy store) or fail to refuse when it should; that no other TX rule or protection changed in the merge.
5. **Keys**: slots migrate intact and never reach a log, a link frame or the store-check output.
6. **Tools**: store-check's CHS2 judgement matches the firmware's.
7. The earlier reviews' open items (review 2 finding 4, review 3 finding 5): still open, settled, or changed.

## Report
`docs/reports/store-v3-review.md`, at most 50 lines: findings ranked (must fix before the radio run, should fix, notes), each with its evidence and a fix in one line; then what the radio run must cover. Commit and push branch `store-v3-review`. Hand back at most 4 lines: the must-fix findings first.
