# aprs-tx: APRS beacons and link-sent packets on 1200 baud FM, through the TX check

Brief `docs/briefs/aprs-tx.md`; Opus high, budget 50 calls. Here `aprs-tx` from `d2a9cb9`; fork `aprs-tx` from `7af89e9a`. No device calls. Written 30 Nov 2026 by the aprs-tx job.

## Items
1. **Beacon, pure part** (`36aab26`): `firmware/packet/beacon.[ch]`. `bcn_set`: 0 off, 1-60 min, the first turn 5-30 s after (spread by the clock's low bits). `bcn_tick(now, can_send, busy)`: SEND; WAIT (busy, held); SKIP_NOFIX (no fix, or no valid frame: that turn skipped); SKIP_BUSY (busy 10 s: skipped, the next turn on time). A turn late by more than the interval counts from now. `bcn_frame`: CALL-SSID > APZ171 via the path, a plain position, the symbol; the call must be 1-6 of A-Z 0-9 (an FT8 call like `VE1ABC/P` sends nothing). `test_beacon` 39 checks, 0 failed: interval, clock wrap, first delay, no fix, busy hold-off and skip, the 50-byte frame against a vector worked out by hand from AX.25 2.2 and APRS 1.01.
2. **Fork glue** (fork `c81bbd4c` glue, `410cb555` wiring; host test here `66ea178`): `drivers/pmr171/pmr171_aprs_glue.[ch]`, its own file (FT8's glue untouched).
   - Path to the TX check: `Pmr171Aprs_Tick` (main loop, before `Pmr171Ft8_Tick`) on a turn: FM, a GPS fix (`Pmr171Gps_Now`), the call from FT8 STATION, then busy = the FM squelch open (only with a squelch threshold set), another source's TX or key, TX on or asked. Then `RadioManagement_Request_TxOn()` unless `RadioManagement_IsTxDisabled()`, as FT8 and CAT: the TX check (TX lock, TX range, hardware bound) runs again in `RadioManagement_SwitchTxRx`, every protection holds. `Pmr171Aprs_Holding()` joins VOX and FT8 in the PTT handler's hold (`radio_management.c`).
   - Audio: `Pmr171Aprs_TxAudio` in `tx_processor.c`'s FM branch, before `TxProcessor_PrepareVoice`, whatever the TX source: silence from key-up until TX is on, then AFSK 1200 at 48 kHz (`hdlc_tx_build`, 40 flags of TXDELAY, 3 of tail; `afsk_mod_render`) at -6 dBFS, silence after the end until TX is off.
   - Ends at once (stop codes in `pmr171_aprs_glue.h`): TX not on within 1 s or the request gone (refused, not retried: the turn already moved on); TX gone (trip, TX timer); a panel key or another source (CAT, link PTT, VOX, tune, FT8; not unkeyed by us); `tx_stop_req`; mode away from FM; APRS BEACON set to 0 (a beacon); the link losing control (a link's frame); a link's PTT off (`Pmr171Aprs_Stop`). At the frame's end: PACKET flags 1 pushed, then unkeyed.
   - Receive-only: `Request_TxOn` refuses every request there, so each beacon ends refused; a link frame gets ERROR 14. `test_aprs_glue` 28 checks (the TX audio demodulated back to the frame, each stop, refused and not retried, no fix, busy, link accept, busy, control lost, stop), `test_aprs_glue_rx` 6 checks: asked once a turn, refused, never keyed, link refused. Both 0 failed.
   - Config ids (fork `410cb555`): 544 APRS BEACON (0-60 min, default 0 off), 545 APRS SSID (0-15, default 9), 546 APRS PATH (0 none, 1 WIDE1-1, 2 WIDE1-1,WIDE2-1; default 1), 547 APRS SYMBOL (0 car, 1 house, 2 walker, 3 bicycle, 4 truck, 5 boat; default 0). `EEPROM_FIRST_UNUSED` 548. Menu rows at the end of the PMR-171 group, after GPS FIX. No existing id or default changed.
3. **Link** (`9fd91a2`, docs `d6f5772`, fork `410cb555`): PACKET goes both ways (`oproto_type_from` 3) and needs control from a client. Flags bit 0: send on FM; the reply is the same PACKET as it starts, the record (flags 1) is pushed when the frame is out; ERROR 3 (bit 0 clear, not AX.25), 9 (not FM), 7 (busy), 14 (receive only). A key-up the TX check refuses sends nothing and gives no record. Python and JS: PACKET in CONTROL_TYPES, out of the web's RADIO_TYPES. Vector `packet_send` (flags 1, the beacon frame).
   - Test changed: `test_oproto.c` listed PACKET among the radio-only types expecting ERROR 8; the brief makes it two-way, so it left that list and a check of the new rule replaced it (`type_from` 3, control needed). `web/test/oproto.test.js` good-vector count 71 to 72. The coordinator should confirm both.
   - Web "Beacon now" and message box: not done (budget). Next.

## Warnings
- The level goes through the TX source's gain, TX filter and ALC like mic audio (FT8 rides USB audio the same way); deviation is unmeasured. The squelch is the busy sense; the APRS decoder's DCD isn't used (it runs only with DECODER APRS).
- A PACKET record pushed when no link has room is dropped, not retried.

## Checks
- Before the final run: `test_beacon` 39/0, `test_aprs_glue` 28/0, `test_aprs_glue_rx` 6/0, `test_oproto` 72 good 47 bad 0 failed; pytest 35 passed; node 57 pass 0 fail (here `d6f5772`).
- Final run (here `d6f5772`, fork `410cb555`): `make -C firmware check test` rc 0, 0 FAIL; hamlib rc 0. `firmware-pmr171` FAILED: `pmr171_aprs_glue.c` included `<stdbool.h>` ahead of `uhsdr_board.h` (`uhsdr_types.h` #error). Fixed in fork `3ef643bc` (the include dropped); the run was stopped, no fork build ran on the fix (budget).

## Device run (owner at the radio, own antenna)
1. FM on the local APRS frequency, GPS fix, FT8 STATION set, APRS BEACON 1: a beacon heard by another receiver or an i-gate within 30 s, then each minute; deviation about 3 kHz.
2. TX lock on: the beacon's key-up refused, no carrier, not retried until the next turn.
3. Mid-beacon: mode to USB, then APRS BEACON 0, then a PTT press: each ends it at once.
4. A PACKET from the web app (flags 1): sent, PACKET record back.

## Next
- First: on fork `3ef643bc`, `make -C firmware check test` (the glue tests), then the three builds one at a time; warnings 37, layout, EEPROM, pin and bool-order checks; `nm` of the rx image.
- Web "Beacon now" button and a message box (PACKET flags 1 built in the app).
- Beacon on the APRS decoder's DCD when it runs; HF 300 baud; messages with retries; a compressed position option.
