# crypt-glue report (3 Dec 2026)

Branch `crypt-glue` in main (from e08c1c0) and the fork (from 382a93d1). Items 1-3 and the push half of 4 done; the status bar, the web half of 3 and item 5 left (Next). Budget: 50 calls.

## Items
- 1, seal and open: main 6e550db (`firmware/cryptlink`, the logic out of the glue), fork c4b63ec7. With Crypt on, every frame the APRS glue keys (link OP_PACKET, beacon, KISS) goes through `cryptlink_send` in `start()`: an APRS tocall ("AP...") destination is sealed APRS-style (`cryptdata_aprs_seal`, path kept, repeated marks dropped), anything else plain (`cryptdata_ax25_seal`). Receive: `push_rec` in the decoder glue opens each packet record once (`cryptdata_ax25_open`); the app and KISS get the opened frame. Keys: loaded at first use and after each KEY_SET or KEY_CLEAR that succeeds. RNG: HSI48, the RNG clock and RNGEN at first use; a clock that never starts reads as an RNG fault.
- Refusals: Crypt on and no key in the slot, an RNG fault, a bad frame: OPE_TX_REFUSED (9); sealed too long for a frame: OPE_BAD_VALUE (3). `start()` returns before TX is requested, so nothing keys; a link send hears it as ERROR for its OP_PACKET seq, a beacon is skipped, a KISS frame is dropped (KISS has no error path).
- Receive choices (defaults I chose): a sealed frame for another Target ID, a failed tag and a replay are dropped; one under a key not held is handed on as heard; with "sealed only" a clear or undecodable frame is dropped. Each chunk of a many-chunk message is handed on as its own frame (no reassembly).
- Chat: one OP_PACKET is one frame, so `cryptdata_chat_seal` (many frames under one session) has no caller yet: a single-frame chat is the same as the plain seal. Next.
- 2, settings: fork 7c7c8253. Menu ids (MENU_PMR171_SET, read by the web page through MENU_READ): CONFIG_PMR171_CRYPT, _CRYPT_KEY, _CRYPT_RX, _OWN_ID, _TARGET_ID, added after CONFIG_PMR171_FDV_SQL so no other id moves; config store ids 566-570 (EEPROM_FIRST_UNUSED 571). Merge note: tuner-glue may take 566 too; renumber one set at the merge.
- 3, time base: fork 19311578, main 21172a7. One `hs_clock_t` in the crypt glue (auto, 10/s, hold 30 s). Sources in order of rank as hopsync rules them: GPS (not fed: hopsync takes GPS only as a pulse and NMEA pair, and no PPS input is glued), the app's TIME_SET (0xA6, control only, no answer), then the RTC (`hs_rtc_set` at start-up and each time the GPS glue sets it). Each pass `hs_utc_trusted` goes into `cryptdata_tx.now_min` and `cryptdata_rx.now_min` (0 when not trusted: the window alone). Cap bit 20 now announced. Web half (link.js TIME_SET) not done.
- 4, CRYPT_STATE: fork 19311578. Pushed to each session past HELLO when it changes, on a HELLO and on taking control (slot 0-3 on the link); HOP_STATE the same way (off, rate 10, time source, synced). Status bar not done.
- 5: not started.

## Tests (on main 21172a7, fork 19311578)
- test_cryptlink 37 checks 0 failed (new; e.g. "crypt on, empty slot: refused", "RNG fault: refused", "plain: no clear text on air", "Target 9: OWN 7 drops it", "sealed only: clear dropped", "11 minutes old: dropped"). test_cryptdata 157/0, test_hopsync 56/0.
- ARM builds not run: the merge check's lock wait timed out at 590 s (`flock -w 590`), so per the brief no second wait. The fork glue has not been compiled: `firmware-pmr171` and `firmware-pmr171-rx` with the layout check, the receive image's free bytes and panelsim are the first step of Next. node --test web/test/ not run (no web change); test_oproto not run (firmware/oproto not touched).

## Next
- First: `tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-rx` on fork 19311578, fix what they report (new includes: cryptlink, hopsync, uhsdr_rtc.h in the crypt glue; hop.c left out of the build on the guess that gc-sections drops hs_channel), the receive image's free bytes.
- Status bar lock with the key id and the receive line (`docs/screen-mockup.html`, "lock"), panelsim.
- `web/link.js` TIME_SET after HELLO and every 30 s on cap bit 20 with half the PING round trip; `web/oproto.js` HOP_STATE decoder, CRYPT_STATE and HOP_STATE on the status line; web tests.
- Chat over many frames (`cryptdata_chat_seal`) needs a send queue in the APRS glue.
- `docs/protocol.md`: cap bit 20 now set on the radio; OP_CAPS comment updated only.
- The hop glue (timer, retune, bursts, Hop rows); the on-air check with the owner there (Waiting on me 22).
