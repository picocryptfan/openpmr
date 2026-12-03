# crypt-glue report (3 Dec 2026, jobs 1 and 2)

Branch `crypt-glue` in main and the fork. Job 1 (from e08c1c0 / 382a93d1): seal and open, settings, time base, CRYPT_STATE. Job 2 (from 2cc3c7f / b2ccd818): the web half and the status bar; the ARM builds not run (below).

## Items
- Seal and open (job 1): main 6e550db (`firmware/cryptlink`), fork c4b63ec7. Crypt on: every frame the APRS glue keys goes through `cryptlink_send`; APRS tocalls sealed APRS-style, others plain. Receive opened once in the decoder glue. Refusals: Crypt on with no key in the slot, an RNG fault, a bad frame: OPE_TX_REFUSED (9); too long sealed: OPE_BAD_VALUE (3). Nothing keys; a link send hears ERROR for its OP_PACKET seq, a beacon is skipped, a KISS frame is dropped (KISS has no error path).
- Settings (job 1, fork 7c7c8253, renumbered at the tuner-4 merge): config ids 619-623 (Crypt, Crypt key, Crypt receive, OWN ID, Target ID), `EEPROM_FIRST_UNUSED` 624. Room in the store for 623 not checked (job 2 item 2 not reached).
- Time sources in order: GPS (not fed yet: no PPS glued), the app's TIME_SET, the RTC. CRYPT_STATE and HOP_STATE pushed on change, HELLO and taking control (fork 19311578, main 21172a7).
- Web (job 2): main 0a79dcb. `link.js` sends TIME_SET after HELLO, on taking control and every 30 s, only with cap bit 20 and control (TIME_SET is a control message, so a listening page would get an ERROR; the brief said only "when the radio has cap bit 20"). It carries the whole last PING round trip (HELLO's before the first PONG), as `docs/protocol.md` says; the radio adds half. `oproto.js` decodes HOP_STATE (0xA4, `Cap.HOP`). A new line under the status: "Crypt on, key 3F2A, heard sealed 3F2A, OWN 12. Hop: synced, GPS, 10 a second, 50 channels". `docs/protocol.md` cap bit 20: 61985d5.
- Status bar (job 2): main f921ecd (`cryptlink_words`), fork 76a35a7f, panelsim stub 3c0fd75. The mockup has no lock, so the smallest change: in the main view's strip, "Crypt 3F2A" in amber after the mode, and the last receive ("sealed 3F2A, OWN 12", "key 00AB not held", "2 failed tags") as the strip's last item, only with Crypt on (it drops first when the strip is full). Panelsim builds the main view without the crypt glue: its stub is Crypt off, so no scene with Crypt on yet.
- Chat over many frames (`cryptdata_chat_seal`): not started; needs a send queue in the APRS glue.

## Tests (main 3c0fd75, fork 76a35a7f)
- `node --test web/test/`: 100 pass, 0 fail (new: crypthop.test.js 4 tests, oproto.test.js HOP_STATE). test_cryptlink 41 checks 0 failed (4 new "words: ..."), test_cryptdata 157/0, test_hopsync 56/0. test_oproto not run (firmware/oproto not touched).
- Not run: the merge check held the lock past my one `flock -w 590` wait (still held at 05:49 UTC); I stopped my waiting run (its session empty, confirmed). The fork glue has never been compiled for ARM; panelsim not run. Free flash bytes: not measured.

## Next
- First: `tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-rx` on fork 76a35a7f (lock rule as in the brief), fix what they report (new includes in the crypt glue: cryptlink, hopsync, uhsdr_rtc.h; mainview now includes pmr171_crypt_glue.h), `tools/check-pmr171-layout.sh` on each ELF, both images' free bytes in bank 1, the store's room for id 623 (where `EEPROM_FIRST_UNUSED` is checked), panelsim `check.py` (590 s).
- A panelsim scene with Crypt on (the stub in `tools/panelsim/main/sim_main.c` would need a sim state).
- Chat over many frames; the hop glue (timer, retune, bursts, Hop rows); the on-air check with the owner there (Waiting on me 22).
