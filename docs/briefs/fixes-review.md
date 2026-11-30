# fixes-review: can a stop without control, or a TX setting re-check, be misused or miss

Agent: pmr171-dev, Opus xhigh (a review of stop and unkey paths before an image with them is flashed). Call budget 25, hard: about 18 for reading and small probes, the last 7 for the report. Written 30 Nov 2026 13:40 UTC by the coordinator. Read only, both repositories.

## Why

`send-fixes` (`docs/reports/send-fixes.md`) lets a link without control stop a send or clear the text queue, and re-runs the TX check while keyed when TX lock, the region or the TX range changes. Both paths end TX; the owner wants every protection to hold in every TX range setting, and no link to change what TX may do without control.

## Read

- `docs/reports/send-fixes.md`, `docs/reports/tx-policy.md` (the check order), `docs/protocol.md` § control.
- The merge: here `git diff af09901^1 af09901`, in `uhsdr/` `git diff HEAD~1 HEAD` on the `Merge send-fixes` commit (find it with `git log --oneline -3`), and whatever code those reach.

## Questions, each answered yes or no with the evidence

1. **Stop without control:** can a link without control do anything but stop with FT8_SEND action 0 or TEXT_SEND's clear with no text (change the queue's content, the station, the parity, start a send, affect another link's state beyond ending TX)? Can a flood of them stall the main loop?
2. **Re-check:** does every change to TX lock, region lock, the region or the TX range (menu, link SET_VALUE, CAT 0x54, a settings import) reach the re-check while keyed? Does it unkey every source (PTT, CAT, link PTT, VOX, FT8 send, tune, the CW keyer)? Can it unkey when the frequency is still allowed, or loop?
3. **Audio:** after a panel-key stop, can any PC audio or tone reach the modulator before TX is off?
4. **Guard:** does the `uhsdr_types.h` guard catch `<stdbool.h>` first in every PMR-171 file, and can it fire wrongly in a correct file?
5. **Receive-only image:** does anything here change its TX refusal?

## Report

`docs/reports/fixes-review.md`, at most 40 lines. Each finding has a severity (blocks a flash of an image with it, fix before release, or note) and its evidence (file and line). End with a one-line verdict.

## Leave alone

No code changes, no device calls, no builds (the merge check's ELFs are in the main checkout's `build/uhsdr/`).

## Done when

The report is pushed on branch `fixes-review` (worktree `~/Work/pmr171-wt/fixes-review` from local `master`; the fork, read only, at its `uhsdr/`). Hand back at most 8 lines.
