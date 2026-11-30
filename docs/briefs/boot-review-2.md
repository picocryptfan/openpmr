# boot-review-2: are the runner's changed write rows and the unconditional watchdog refresh safe to use

Agent: pmr171-dev, Opus xhigh (a review of the runner's write rows before their first write on the radio, and of fault code that runs on it). Call budget 22, hard: about 15 for reading and small probes, the last 7 for the report. Written 30 Nov 2026 07:38 UTC by the coordinator. Read only, both repositories.

## Why

`boot-fixes-2` (`docs/reports/boot-fixes-2.md`) changed every write row of `tools/swd/run.py`: each now reads the heartbeat and the DTCM words first and writes the IWDG refresh key before each program step. The receive-only image's first flash (`docs/device-runs.md` § Plan, 7 steps, waiting on the owner's OK) runs these rows. In the fork, the boot and every pass now write the refresh key whether or not a fault left its mark.

## Read

- `docs/reports/boot-fixes-2.md`, `docs/reports/boot-review.md` § 1 and § 2.
- The diffs: here `git diff 2888676 f7f1308`, in `uhsdr/` `git diff a33b0fde d7f141a8`.
- Whatever they reach in `tools/swd/run.py` (the write rows, the guards, the reset rows) and `drivers/pmr171/pmr171_fault.c`.

## Questions, each answered yes or no with the evidence

1. **The write rows:** does each still write only the sectors it did before? Is the new IWDG write only `0xAAAA` to `IWDG1` `KR`, never another key, another register or a flash address? Can a failed read before the write stop a restore?
2. **The refresh key with the IWDG stopped, or in window mode:** is a refresh harmless when the IWDG isn't running, and does any code here or in the fork set the window register (a refresh outside a window resets the part)?
3. **The fork:** does the boot still never write the start key, and the stretch run only with the mark?
4. **The receive-only plan:** is the 7-step plan still safe with the changed rows, or should its first run use the runner as it was before `boot-fixes-2` (`2888676`)? Say which and why.
5. **`dtcm-reset`:** should it write a test value at `0x2001FF0C` (RAM) so the row proves the mark survives without a fault first? Say what the reset rows' allowed writes would need.

## Report

`docs/reports/boot-review-2.md`, at most 35 lines. Each finding has a severity: blocks the receive-only flash, blocks a flash of the normal image, fix before release, or note, with its evidence. End with a one-line verdict.

## Leave alone

No code changes, no device calls, no builds. `settings-fixes` and `broadcast-fm` are building in other worktrees.

## Done when

The report is pushed on branch `boot-review-2` (worktree `~/Work/pmr171-wt/boot-review-2` from `origin/boot-fixes-2` `f7f1308`; the fork, read only, detached at `d7f141a8`). Hand back at most 8 lines.
