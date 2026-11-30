# aprs-tx: APRS beacons and link-sent packets on 1200 baud FM, through the TX check

Brief `docs/briefs/aprs-tx.md`; Opus high, budget 50 calls. Here `aprs-tx` from `d2a9cb9`; fork `aprs-tx` from `7af89e9a`. No device calls. Running record.

## Items
1. **Beacon, pure part** (`HASH1`): `firmware/packet/beacon.[ch]`. `bcn_set` (0 off, 1-60 min; the first turn 5-30 s after, spread by the clock's low bits), `bcn_tick(now, can_send, busy)`: SEND, WAIT (busy, held), SKIP_NOFIX (no position or nothing to send: that turn skipped), SKIP_BUSY (busy 10 s: skipped, the next turn on time). A turn late by more than the interval counts from now. `bcn_frame`: call-SSID > APZ171 via the path, a plain position (`aprs_pos_build`), the symbol. `test_beacon` 39 checks, 0 failed: interval, wrap, first delay, no fix, busy hold-off and skip, the frame's 50 bytes against a vector worked out by hand from AX.25 2.2 and APRS 1.01.

## Next
- Item 2, the fork glue.
