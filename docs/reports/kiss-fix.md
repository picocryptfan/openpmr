# kiss-fix report

Job `kiss-fix` (brief `docs/briefs/kiss-fix.md` on `master`), 30 Nov 2026. Base: main `769d9eb` (send-review), fork `4b9dbcbc` (kiss-tnc). Fixes send-review-2 findings 1-4. No device calls. Fork `bf2260e2`, main `3b5dbe1` (code and tests).

## Items
1. **Control** (fork `bf2260e2`): `kiss_other_ctl` is checked when a frame is queued, again in `kiss_turn` before the key-up, and on every `run()` pass of a W_KISS send. A link taking control ends the send (`APRS_S_LINK`) and drops the queued frame; each counted in `kiss_ctl_drops`. Tests: `test_aprs_glue` "control: ..." (3 checks).
2. **Port drop** (fork `bf2260e2`): new `Pmr171Aprs_KissClosed(port)`, called from the oproto glue's `port_closed`, which every close goes through (DTR moving, USB gone, the 5 s idle drop, Bluetooth's DISCONNECT and idle). It drops that port's queued frame and ends its KISS send at once (`APRS_S_CLOSED`), counted in `kiss_close_drops`; the other port's are left alone. Tests: `test_aprs_glue` "close: ..." (5 checks). The ways a port closes are glue paths with no host harness: tested at the `KissClosed` entry, per port, not per way.
3. **Channel hold** (fork `bf2260e2`): `kiss_held` adds each W_KISS send's keyed time; it starts again when a send keys `KISS_HOLD_GAP_MS` (2000) or more after the last KISS send ended. When it reaches the TOT (`pmr171_tot_timer` 40-60 s; `KISS_HOLD_NO_TOT_MS` 30000 when off) the send ends (`APRS_S_HOLD`) and KISS rests `KISS_REST_MS` (10000): queued frames are dropped in `kiss_turn`, counted in `kiss_rest_drops`. Only W_KISS counts. Tests: `test_aprs_glue` "hold: ..." and "rest: ..." (back to back adds up, a 1.7 s gap keeps adding, a 2 s gap starts afresh, back to back hits the cap at 30 s, the cap follows the TOT, frames in the rest dropped, a beacon and a link's frame go in the rest and aren't counted, keyed again after 10 s). FT8 keys outside this glue, so the cap can't touch it.
4. **USB overflow** (fork `bf2260e2`, main `3b5dbe1`): at a full ring `Pmr171Oproto_UsbReceive` marks a gap bit at the slot of the next byte (`op_gap`, 256 bytes) and counts `op_overflows`; `usb_pass` calls the new `kiss_port_cut` on reaching that slot. It drops the open KISS frame (counted in `cut_drops` when it held data) and leaves the port outside a frame, so a lost FEND can't join two frames' pieces. USB unplug clears the bits with the ring. Tests: `test_kissport` (4 checks: cut inside a frame, outside one, the next frame whole, a gap across two frames). The ring itself is glue only, not host-tested. The Bluetooth ring was not changed.
5. **Docs** (main, docs commit): `docs/protocol.md` §1 port sharing (KISS split, gaps, the send rules), `docs/coverage.md` row "AX.25, KISS TNC". No settings list in `docs/` names config ids (searched for APRS SYMBOL and 54x): KISS TNC, id 548, default off, is in the protocol.md bullet instead.

## Numbers chosen
Gap 2 s, cap the TOT or 30 s, rest 10 s (all from the brief), as named constants in `pmr171_aprs_glue.c`. A send ended by the cap ends mid-frame, so the total stays inside the cap.

## Check results
Pending.

## What a device run would confirm
1. APRSdroid on Bluetooth, KISS TNC on, owner present with OK: a frame keys; a CAT or web-app link on USB taking control ends it.
2. Unplugging USB during a KISS send from a USB program ends TX at once.
3. A program sending back to back stops at the TOT, then nothing keys for 10 s.

## Next
Run the checks on the final commits, fill in the results.
