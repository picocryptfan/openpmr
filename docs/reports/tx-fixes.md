# tx-fixes: tx-review's fixes to the TX protection

Job of 29 Nov 2026, brief `docs/briefs/tx-fixes.md`, branch `tx-fixes` here and in the fork. Finding numbers are `docs/reports/tx-review.md`'s.

## Done (here, `firmware/`)
- Core (`firmware/txprotect`): a trip's latch drops only after `TXPR_RELEASE_MS` (500) unkeyed with no key request (`key_req` replaces `ptt_held`); `pa_off` at every trip; the audio-clock watchdog `TXPR_CLOCK_STALL_MS` (100, new reason `NO TX: AUDIO CLOCK`, also refuses key-up while the clock is still) and the SWR-result watchdog `TXPR_SWR_STALL_MS` (250, threshold on, not in the scan; `NO TX: NO SWR READING`); `dt_ms` is 32 bits, counted in full; `txpr_step` (step-down held, the user's level from before tune); `txpr_swr_step` (the one-time VSWR step).
- Meters (`firmware/meters`): reflected at or above forward reads `swr_max` at any power over 0.08 W; an SWR under 1 or NaN goes on as NaN.

## Next
- The fork's glue, then the builds.
