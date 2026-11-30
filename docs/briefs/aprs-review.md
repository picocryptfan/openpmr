# aprs-review: can an APRS beacon or a link-sent packet key TX past the rules

Agent: pmr171-dev, Opus xhigh (a review of a path that keys TX with no hand on the radio, before an image with it is flashed). Call budget 28, hard: about 20 for reading and small probes, the last 8 for the report. Written 30 Nov 2026 14:21 UTC by the coordinator. Read only, both repositories.

## Why

`aprs-tx` (`docs/reports/aprs-tx.md`) adds a beacon timer that keys TX on FM with no hand on the radio, and lets a link with control send an AX.25 frame. The owner's rules: TX unlocked by default, but every key-up passes the TX check (`docs/reports/tx-policy.md`) and every protection holds in every TX range setting; a link changes nothing that matters without control (`docs/protocol.md` § control).

## Read

- `docs/reports/aprs-tx.md`, and the branch: here `git diff master...aprs-tx`, in `uhsdr/` `git diff pmr171...aprs-tx`, and whatever code those reach (`RadioManagement_Request_TxOn`, the TX source switch, the FM TX audio path, the TOT, the trip path, `send-fixes`' re-check while keyed).
- An ELF only after `pgrep -f build-uhsdr` shows nothing: the coordinator's builds of the branch go to `~/Work/pmr171-wt/aprs-tx/uhsdr/../build/uhsdr/` (the `aprs-tx` worktree's `build/uhsdr/`) until about 15:00 UTC.

## Questions, each answered yes or no with the evidence

1. **Key-up:** does every beacon and every link-sent frame key only through the TX check, in FM only, with TX lock, the TX range, the hardware bound and the SWR trip applied? Can a refused key-up retry in a loop?
2. **Ending:** does a send end at once on PTT off from any link (no control needed), a trip, the TOT, a mode or frequency change, turning the beacon off, a USB or Bluetooth drop, and the end of the frame? Can the TX audio source be left on the APRS samples after TX ends, or the PC or mic audio reach the air during a beacon?
3. **Timer:** can the scheduler key more often than its interval, key with no position, or key while the channel is busy past its hold-off? Does a beacon at power-up need the owner (default off, id 544)?
4. **Link:** does PACKET with flags bit 0 need control in every path? Can a frame from the link be longer than the TX buffer, or carry bytes that upset the HDLC framing (bit stuffing, flags)?
5. **Receive-only image:** with `-DPMR171_RX_ONLY`, is every beacon and link-sent frame refused, and is the APRS send code linked at all?
6. **Settings:** ids 544-547 at the end, no existing id or default changed, `EEPROM_FIRST_UNUSED` 548, the store's bound on the PMR-171 still above it.

## Report

`docs/reports/aprs-review.md`, at most 45 lines. Each finding has a severity: blocks a flash of an image with it, fix before release, or note, with evidence (file and line). End with a one-line verdict.

## Leave alone

No code changes, no device calls, no builds of your own.

## Done when

The report is pushed on branch `aprs-review` (worktree and fork read-only copy in the start message). Hand back at most 8 lines.
