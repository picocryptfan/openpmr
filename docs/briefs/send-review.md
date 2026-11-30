# send-review: can a KISS frame or a fixed APRS send key TX past the rules

Agent: pmr171-dev, Opus xhigh (a review of paths that key TX from a phone or laptop program with no hand on the radio). Call budget 32, hard: about 24 for reading and small probes, the last 8 for the report. Written 30 Nov 2026 15:55 UTC by the coordinator. Read only, both repositories.

## Why

`docs/reports/aprs-review.md` found four things to fix in `aprs-tx`; `aprs-tx-fix` (`docs/reports/aprs-tx-fix.md`) fixed 1-4 and left 5, 7 and 9 open. `kiss-tnc` (`docs/reports/kiss-tnc.md`) then let any program that speaks KISS over USB or Bluetooth send a frame on the air through the same entry. The owner's rules: TX unlocked by default, but every key-up passes the TX check (`docs/reports/tx-policy.md`) and every protection holds in every TX range setting.

## Read

- The three reports above, `docs/protocol.md` § links and § control.
- Fork: `git diff 3ef643bc 8ce6ad63` (the fixes) and `git diff 8ce6ad63 4b9dbcbc` (kiss-tnc) in `uhsdr/`, and the code they reach. Main: `git diff 742e652 571e0e0` (kiss-tnc), and the fixes' commits `482034e` and `4c716bd`.

## Questions, each answered yes or no with the evidence

1. **Fixes:** are findings 1-4 fixed as the fix report says? Do 5, 7 and 9 keep the severity given?
2. **Key-up:** does every KISS data frame key only through the TX request and TX check, only with KISS TNC on (id 548, default off), only on FM, bound in time? Is it refused, or not linked, with `-DPMR171_RX_ONLY`? While another port's link holds control, or another send (FT8, a beacon) is keyed, is it refused?
3. **Ending:** does a KISS send end at once on PTT off from any link, a trip, the TOT, a frequency or mode change, KISS TNC turned off, and the port dropping? Is the TX audio source put back every time?
4. **The split:** can a CAT program's bytes become a KISS frame, or a KISS payload (holding `A5` or `C3 5A`) reach the A5 CAT or our decoder as a command, for example one that keys TX? Are frame length, escapes (`FESC`, `TFEND`, `TFESC`) and per-port buffers bounded, with overflow dropped and counted?
5. **Channel access:** can KISS commands (TX delay, persistence, slot time, TX tail) make the radio key longer than the 4 s frame bound or hold the channel? Is the 500 ms cap on TX delay enforced everywhere it's read?
6. **Air to KISS:** can frames from the air flood a port, overflow a buffer, reach a port that never sent KISS, or make the radio transmit?

## Report

`docs/reports/send-review.md`, at most 50 lines. Each finding has a severity: blocks a flash of an image with it, fix before release, or note, with its evidence (file and line). End with a one-line verdict.

## Leave alone

No code changes, no device calls, no builds.

## Done when

The report is pushed on branch `send-review` (worktree `~/Work/pmr171-wt/send-review` from `kiss-tnc` at `571e0e0`, fork detached at `4b9dbcbc` in its `uhsdr/`). Hand back at most 8 lines.
