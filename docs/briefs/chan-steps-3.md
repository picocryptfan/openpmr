# chan-steps-3: the review's findings 2 and 3, and its doc notes

Agent: pmr171-dev, Opus high (stored user data: the channel records). Call budget 55, hard: 8 for reading, 22 for the fixes and tests, 25 for the checks and the report. Run each long run detached with a summary file and wait on it yourself in calls of at most 280 s (`timeout 280 tail --pid=PID -f /dev/null`); a `timeout` around `tools/capped.sh` does not stop the run it starts, so wait on the pid instead. Never end a turn with a run going. Never guess (a hard rule since 8 Dec 2026). Written 9 Dec 2026 by the coordinator.

## What (worktree `/home/user/Work/pmr171-wt/chan-steps`, branch `chan-steps`, pull first)
Read `docs/reports/chan-steps-review.md` whole.
1. **Finding 2**: a channel set over the link on a slot that wasn't in use starts with a clean extension (no step, DCS or level left from a cleared channel), as the radio's own save does (`chanui.c:120`); a set on a slot in use keeps what the message doesn't name. Test it, and show it failing before the fix.
2. **Finding 3**: a test that sends a channel set without tag 0x0D to a radio in power steps and checks the stored step is untouched (in use) or clean (new); show it failing with the tag check at `memmap.c:295` dropped.
3. **Finding 1** is accepted (the coordinator's call): add one line to `docs/reports/chan-steps.md` and a known-bug line in `docs/public/release-notes-test9.md` on branch `release-notes` is the coordinator's; you only make the code comment at `chanui.c:215` say it plainly.
4. **Notes**: the docs say an older build reads the step as "not above it" (steps 7-24 read as step 6), not "near it"; the tag 0x0D doc line right for watts models; the web label right on radios without the channels capability. The 25 hard-coded in four places: one constant if it's a small change, else list them.

## Leave alone
As in `docs/briefs/chan-steps.md`. No device, no key-up.

## Checks
As in `docs/briefs/chan-steps.md` § Checks, on the final code (ELF `chan-steps-3-<fork hash>.elf`). A § chan-steps-3 in `docs/reports/chan-steps.md`, at most 10 lines: per item file:line, tests and which failed before, checks with counts, the ELF. Hand back at most 4 lines.
