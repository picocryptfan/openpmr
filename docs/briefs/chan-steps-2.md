# chan-steps-2: keep the channel extension readable by older builds

Agent: pmr171-dev, Opus high (stored user data: the channel records). Call budget 55, hard: 12 for reading, 25 for the change and its tests, 18 for the checks and the report. Run each long run detached with a summary file and wait on it yourself in calls of at most 280 s (`timeout 280 tail --pid=PID -f /dev/null`); never end a turn with a run going. Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026). Written 9 Dec 2026 by the coordinator.

## Why
`docs/reports/chan-steps.md`: the extension went to layout 2, so an older OpenPMR build (test.6 is public) reads every channel edited by this one as having no extension: DCS off and power as the VFO, until edited there. A user who goes back to an older build would lose DCS on those channels without being told.

## What to do (worktree `/home/user/Work/pmr171-wt/chan-steps`, branch `chan-steps`, both repositories)
1. Find whether byte 5 of a layout 1 extension is 0 in every record any build wrote: every writer of the extension (`chan_set_ext`, the link's CHAN_SET, the web's CSV import, any store migration or stock import, defaults), file:line each.
2. If it is always 0: keep the version byte at 1; byte 5 holds the step 1-25, and 0 there means "use byte 2's level as before" (level 0 is "as the VFO", so step 0 keeps that meaning). Byte 2 stays the nearest UHSDR level for the step, as now, so an older build reads DCS and a power near the step. Old records then need no mapping on read beyond what byte 2 gives. If any writer could leave byte 5 non-zero in layout 1, keep layout 2 and say which writer and why in the report.
3. Tests: an extension written by this build read by the layout 1 rules (DCS and level as an older build sees them); an old record with byte 5 = 0 reads as its level's step; every step round-trips; show two failing with their edit taken out. Update `docs/protocol.md` or the record docs only where they name the layout.

## Leave alone
As in `docs/briefs/chan-steps.md`. No device, no key-up.

## Checks
As in `docs/briefs/chan-steps.md` § Checks, on the final code (ELF `chan-steps-<fork hash>.elf`). Add a § chan-steps-2 to `docs/reports/chan-steps.md`, at most 10 lines: item 1's answer with file:line, what changed, tests, checks with counts, the ELF. Hand back at most 4 lines.
