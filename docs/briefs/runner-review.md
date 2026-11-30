# runner-review: is master's SWD runner, with runner-fixes, safe for the flash and the restore

Agent: pmr171-dev, Opus xhigh (a review of the tool that writes and restores the radio's flash). Call budget 25, hard: about 18 for reading and stand-in runs, the last 7 for the report. Written 30 Nov 2026 08:40 UTC by the coordinator. Read only, both repositories.

## Why

`boot-review-2` (`docs/reports/boot-review-2.md`) passed the runner at `f7f1308` for the receive-only flash and asked for three changes before release; `runner-fixes` (`docs/reports/runner-fixes.md`) made them, and its merge is now master's runner. The device plan (`docs/device-runs.md` § Plan) uses the reviewed `f7f1308` runner until this review passes master's. If the runner is wrong, a flash or a restore can leave the radio without its stock firmware or its store.

## Read

- Both reports, `docs/device-runs.md` (the rules near line 38-44 and § Plan), and the merge: `git diff 260d080^1 260d080`.
- `tools/swd/run.py` and its tests, open by function; the fork (read only) where the runner's reset words must match the image (`0x2001FF0C` and the words before it).
- Run the stand-in tests if you need to: `~/Work/.venv/bin/python -m pytest -q tools/swd`.

## Questions, each answered yes or no with the evidence

1. **Sectors:** can any row, by any argument or failure, erase or write sector 0, 14 or 15, or the serial EEPROM? Are the allowed command lists unchanged, or tighter?
2. **The read before a write:** can that new session halt the core, write anything, or leave the probe or the target so the write that follows goes wrong? When it fails, the row prints one line and goes on to the write: is that safe, or should it stop?
3. **`IWDG1RSTF`:** right register, right bit, read without a halt? Does every write row stop on it before any erase, exit 3, and say to power-cycle?
4. **`dtcm-reset`:** do the four words and their addresses match what the fork's image reads, in the receive-only image `rx-eab2844b.elf` (fork `eab2844b`) as well as master's fork?
5. **After a failure:** counting only "wrote N bytes from file" lines, does each write row (`flash-boot-test`, `restore-app`, `restore-store`) name the right restore, stores first, in every failure order? Can it ever say nothing was written when an erase began?
6. **The stand-in:** does every line the tests feed the stand-in come from the installed `openocd` (`strings`, its source, or a recorded run), so no pass rests on a line the real tool never prints?
7. **The plan:** with master's runner, are the 7 steps still in a safe order? Say whether the plan can switch to master's runner.

## Report

`docs/reports/runner-review.md`, at most 40 lines. Each finding has a severity: blocks the flash with master's runner, fix before release, or note, and its evidence (file and line). End with a one-line verdict.

## Leave alone

No code changes, no device calls, no `openocd` against the probe.

## Done when

The report is pushed on branch `runner-review` (worktree `~/Work/pmr171-wt/runner-review` from local `master` `66bbe93` or later; the fork, read only, detached at `14f82dea` at its `uhsdr/`). Hand back at most 8 lines.
