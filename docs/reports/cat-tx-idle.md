# cat-tx-idle: a quiet USB CAT key-up ends after 120 s

Brief: `cat-tx-idle` (22 Dec 2026, the owner's yes to question 74). Branch `cat-tx-idle`, based on #307's head `523bd3a8` (approved by Aram at that head), which holds #216's approved head `2dc2db72`. No radio, no key-up.

## What changed (commit c82888175)
- `pmr171_cat_glue.c`: `cat_tx_idle()`, run after each pass of the FT-817 driver (`ft817_service`). Every CAT byte from the PC on USB counts (`usb_cat_n`, raised in `ft817_put` for USB and in `pmr_ring_put`, the stock frames' ring). When the FT-817 driver holds a key-up that came on USB, not by the virtual RTS PTT, and no such byte has come for 30 s, it unkeys as the driver's own PTT off does and notes refusal 69, so the links get PTT_STATE off with code 69 and the screen shows "TX off: no CAT poll for 30 s".
- `firmware/txrefuse`: `TXR_CAT_IDLE = TXR_AT(69)`, wire code 69 named in the enum (fix-328), so it stays 69 in any merge order; `web/oproto.js` lists 69.
- Untouched: the radio's PTT, the app's PTT (open protocol), FT-817 key-ups on RS-232 or Bluetooth, the virtual RTS PTT's key-up, and the TX timer.

## Tests
- Before the fix (test edits only): `test_catptt_glue` 5 failed (cases 20, 20b, 20c).
- On c82888175: `test_catptt_glue` ok (0 failed), `test_txrefuse` ok, `test_pttwait` 0 failed, `test_txchain` 0 failed, `test_txrefuse_glue` 0 failed; `node --check web/oproto.js` ok.
- New cases (test 20): 30 s quiet unkeys once with code 69 and not a second time; a new PTT on keys again; an FT-817 poll, a lone byte and a stock-frame byte each restart the 30 s; RS-232 bytes don't hold a USB key-up; RS-232, Bluetooth, virtual RTS and our CAT's key-ups stay past 600 s; the TX timer's drop still ends a polling program's key-up and the rule adds nothing after it.
- Firmware build: queued in the coordinator's build queue (`fw cat-tx-idle`), result not known at hand-back.

## Choices
- Any CAT byte on USB restarts the time, the stock frames' too; a line-state request (DTR, RTS) does not.
- All modes, CW too: in CW a program keyed by CAT that sends CW on DTR and sends no CAT byte for 30 s is unkeyed.
- Our CAT's own key-up on USB (A5 A5 frames) has the same rule since fix-328-2.

## Docs
`docs/protocol.md` (code 69), `docs/manual/05-transmitting.md` (the 30 s rule and the poll a program needs), `docs/test-plan-usb.md` (keep-alive line).

## fix-328 (Aram's review, 22 Dec 2026; commit bdc7626df)
- Explicit codes: `TXR_AT(code)` in `txrefuse.h`; `TXR_TUNER_RELAYS = TXR_AT(63)`, `TXR_CAT_IDLE = TXR_AT(69)`; codes 64-68 are gaps here (no text, `txr_wire` 0). `TXR_WIRE_CAT_IDLE` and its case in `txr_wire` removed.
- Tests: `test_txrefuse` checks the codes from 48 against `docs/protocol.md` both ways; `web/test/oproto.test.js` checks `TX_CHECKS_MORE` against the same docs set. Before the fix the web test failed on the old list (57-60, 62, 63 missing; 1 failed of 1 run alone); `web/oproto.js` now lists them.
- On bdc7626df: test_txrefuse ok, test_txrefuse_glue 47 checks 0 failed, test_catptt_glue 0 failed, oproto.test.js 23 of 23. Firmware build queued (`fw cat-tx-idle`), result not known at hand-back.
- Merges: chan-txoff (64), relay-follow (65), pa-derate (66), fix-15-fm28-path (67, 68) need `= TXR_AT(n)` on their enum lines, and web entries for 64-66, or both tests fail.
- WSPR and JT65: no default stays silent past 30 s (WSJT-X and JS8Call poll every 1 s through TX). fldigi keyed by a Hamlib or RigCAT command sends nothing while keyed (`hamlib.cxx:364`, `rigio.cxx` `rigCAT_loop`) and is cut at 30 s. Citations in the #328 comment. Correction: `cat-unkey-2.md:40` said fldigi's `hamlib_bypass` is never set true; it is set at each PTT on.
- Question for the owner (in the #328 comment): A (recommended) start the 30 s only once a CAT byte has come during the key-up; B keep 30 s and document fldigi; C TX timer only.

## fix-328-2 (the owner's yes to questions 101 and 104 on #328, 22 Dec 2026; commit 2304fd647)
- 104, option A: the 30 s starts only once a CAT byte on USB has come during the key-up. `cat_tx_idle` keeps per path (FT-817, ours) whether the key-up was keyed at the last look (`idle_was`) and whether a byte has come since (`idle_armed`); bytes counted up to the look that first sees a key-up, the command that keyed it among them, start nothing. With no byte during the key-up, the TX timer ends it (fldigi's case).
- 101: our CAT's key-up on USB (A5 A5 frames, Hamlib's PMR-171 model) has the same rule; it ends by `glue_set_ptt(false)` and notes 69. On RS-232 or Bluetooth it stays, as the FT-817 one.
- Edge: bytes that come in the pass a key-up starts, after its command, count as before it, and the next byte starts the 30 s. A PTT off then on within one pass leaves the key-up seen, so the second command's bytes start the 30 s.
- test_usbq did not build on 71c21cd0 (`usb_cat_n` and `cat_tx_idle` undeclared: c82888175 put them in `ft817_put` and `ft817_service`, which it cuts from the glue). Its Makefile rule now cuts the idle state and `cat_tx_idle` too, so the rule runs there as written.
- Tests: before the fix (the new tests on the glue of 71c21cd0) test_catptt_glue 5 failed (cases 20 and 20f). Cases: no byte after the key-up command keeps TX past 600 s; a poll before the key-up starts nothing; a byte during it, then 30 s quiet, unkeys once with 69; each byte restarts the 30 s; a re-key needs its own byte; RS-232 and Bluetooth key-ups, ours and FT-817, and the virtual RTS PTT's stay with a USB byte during them; ours on USB as the FT-817 one.
- Firmware build: queued (`fw cat-tx-idle`), result not known at hand-back.
- Docs: manual 05, `docs/protocol.md` (69), `docs/test-plan-usb.md` say both rules.

## fix-328-3 (the owner's yes to questions 109 and 110 on #328, 22 Dec 2026; commit d5cd3feee)
- Why: Hamlib's FT-817 driver reads the TX status (F7) right after each key-up it sends (`ft817.c:1679`), which started the 30 s, so fldigi and QSSTV were cut at 30 s.
- 109: CAT bytes in the first 10 s of a USB CAT key-up (FT-817 or ours) don't arm the idle time. `cat_tx_idle` keeps per path when a look first saw the key-up (`idle_up`); a byte arms it only 10 s or more after that.
- 110: the idle time is 120 s. Both times are `PMR171_CAT_IDLE_MS` and `PMR171_CAT_IDLE_GRACE_MS`, side by side in `pmr171_cat_glue.c`; test_catptt_glue and test_usbq now take them from the glue (the Makefile copies the two lines) instead of their own copies. Refusal text: "TX off: no CAT poll for 120 s" (29 characters, limit 32); `web/oproto.js` the same.
- Edge: a PTT off then on within one main-loop pass leaves the key-up seen, so its 10 s counts from the first key-up's start.
- Tests: on the glue before the fix, test_catptt_glue 8 failed (cases 20, 20b, 20c, 20f, 20g, 20h). New cases: F7 reads at 50 ms, 5 s and 9.999 s keep the key-up past 600 s; a poll 10 s in arms it, unkeyed at 120 s after it, not 119.999 s, once, 69; the same for our CAT; the earlier cases moved to 120 s, other links' bytes now 11 s in. After: test_catptt_glue 0 failed, test_usbq 168 checks 0 failed, test_txrefuse, test_catfreq_glue, test_modekey_glue ok, web oproto 23 passed.

## fix-328-4 (review-328-3's findings, 22 Dec 2026; commit 641686172)
- M2: `Pmr171TxProtect_Unkey` (every protection trip, the TX timer's included) now calls `CatDriver_DropPtt`, as the refusals do. Chosen over a check in `cat_tx_idle` for "CAT's own key-up": the flags stay the one state, and a stale flag did more than feed the rule: it held the trip's latch (`key_req`), so nothing keyed until it dropped. Tests 20e2 (FT-817) and 20e3 (our CAT) in test_catptt_glue, which now runs the protection glue's own unkey (cut by the Makefile): 4 checks fail with 696ca5988's glue.
- L1: `cat_tx_idle` keeps each path's PTT-on count (`Ft817Cat_KeyAt`, `cat_ptt_at`); a new count, a re-key on the same link included, restarts the 10 s. Test 20e4 fails with 696ca5988's glue.
- L2: test_usbq's cut takes any `idle_n` state line; its new `idle_grace` cases fail 2 checks with d5cd3feee^'s glue instead of not building.
- M1: manual 05, protocol.md and test-plan-usb.md say the rule acts only with the TX timer off, as above.
- Not checked: whether the open protocol's and the Bluetooth mic's PTT flags outlive a trip the same way.

## Next
The coordinator merges after #216 and #307. A device check, keyed by FT-817 CAT over USB with the program stopped, is for the owner's test list.
The firmware build of fix-328-3 and Aram's re-review; then the merges listed under fix-328.
