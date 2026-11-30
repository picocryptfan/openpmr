# hold-review: can a link send key TX past the rules, or leave it keyed

Agent: pmr171-dev, Opus xhigh (a review of a TX key path before an image with it is flashed). Call budget 30, hard: about 22 for reading and small probes, the last 8 for the report. Written 30 Nov 2026 12:34 UTC by the coordinator. Read only, both repositories.

## Why

`ft8-tx` lets a phone or laptop on our protocol start an FT8 send (0x95-0x97); `send-review` (`docs/reports/send-review.md`) found nothing held TX on for the send's length, and `send-hold` (`docs/reports/send-hold.md`) added the hold and the silent unkey. `build-tidy` (`docs/reports/build-tidy.md`) then changed `Pmr171Vox_Holding` and `Pmr171Vox_Locked` to return `int`, in the same PTT path. The radio must never key past the rules in `docs/reports/tx-policy.md`, and must always unkey.

## Read

- The two reports above, and the merges: here `git diff 6f8f946^1 6f8f946` and `git diff 3a93ce6^1 3a93ce6`; in `uhsdr/` `git diff ab611ebb^1 ab611ebb` and `git diff d880471e^1 d880471e`.
- Whatever code those reach: the PTT handler in the main loop, `pmr171_ft8_glue.c`, `pmr171_vox_glue.[ch]`, the CAT PTT hold, `pmr171_txpolicy_glue.c`, `firmware/ft8` (the send state), `firmware/oproto` (control, 0x95-0x97).
- An ELF only if you need one: `tools/build-uhsdr.sh firmware-pmr171` once in your worktree, after `p=$(pgrep -o -f '^[^ ]*bash [^ ]*build-uhsdr\.sh') && timeout 1500 tail --pid=$p -f /dev/null`.

## Questions, each answered yes or no with the evidence

1. **Key:** does every send key-up go through the TX check (hardware bound, TX lock, region lock, TX range, protections), at the start and for the whole send? Can a send start without control, or from a link that lost control?
2. **Unkey:** does the send always end: at the end of the slot, on Stop, on the watchdog (id 524), on a dropped link, on a protection trip, at the TOT, on a mode or band change, when another hold (CAT, VOX) ends at the same time? Can two holds keep each other on?
3. **Audio:** is TX audio silent from the unkey until TX is fully off, and can the modulator run with TX off?
4. **Types:** after `build-tidy`, do every caller and the definition of `Pmr171Vox_Holding`, `Pmr171Vox_Locked` and the FT8 hold agree on type and meaning across the C files that `#include <stdbool.h>` and those that use UHSDR's `bool`? Name any other function crossing that boundary.
5. **Receive-only image:** with `-DPMR171_RX_ONLY`, is the send absent (no `fx_tx_` symbols) and a 0x96/0x97 refused with code 14?
6. **Device steps:** are the send's device steps in `docs/reports/send-hold.md` in a safe order, each key-up with the owner present and on the owner's antenna through the ATU (no dummy load), at the lowest power?

## Report

`docs/reports/hold-review.md`, at most 50 lines. Each finding has a severity: blocks a flash of an image with it, fix before release, or note, and its evidence (file and line). End with a one-line verdict.

## Leave alone

No code changes, no device calls. `gps` and `aprs-fix` may be running in the link and decoder code: read, don't wait on them.

## Done when

The report is pushed on branch `hold-review` (worktree `~/Work/pmr171-wt/hold-review` from local `master` `3a93ce6` or later; the fork, read only, at its `uhsdr/`). Hand back at most 8 lines.
