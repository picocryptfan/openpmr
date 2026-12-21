# bye-handoff: the first CAT frame after a link BYE (21 Dec 2026)

Briefs: `bye-handoff`, `bye-handoff-2` (review 1's 12 points), `bye-handoff-3` (review 2's N1-N7). Branch `bye-handoff` from `origin/master` at 81c55f29. No radio, no firmware build.

## Cause (master at 81c55f29)
- Each USB OUT packet goes first to `Pmr171Oproto_UsbReceive`; a packet it takes never reaches the CAT parser. It takes a packet when bytes are queued (`op_open`), a HELLO's claim holds (`rts.hello`, until DTR falls), the decoder is inside a frame, it starts C3 5A, or KISS wants it.
- The BYE touches neither flag, so the CAT frame after a BYE goes to the ring and the decoder skips it: lost, not late (19 times in the 21 Dec USB rows).

## Fix (e1818b6c, 260c3c58, 29ce081a)
- `firmware/oproto`: `oproto_usb_take` follows where link frames end as the interrupt takes them, CRC checked; `oproto_usb_route` is the interrupt's rule: master's gate, except a CAT frame's start (A5 A5, or a 5-byte FT-817 command) after a BYE with nothing else open.
- 29ce081a: a claimed packet is followed only when it starts C3 5A or continues a followed frame; any other claimed packet is taken whole, unfollowed, and sets `other` (N1). USB FT-817 bytes that come while a BYE the interrupt saw is still queued wait in the CAT glue (`ft817_usb_put`, 64 bytes, dropped at a USB disconnect) and go to the FT-817 driver, in order, once the main loop has taken the BYE (`ft817_usb_release`, before `ft817_service`) (N2). After a BYE, a 5-byte packet starting C0 and ending BB or BC (FT-817 EEPROM read or write, which `kiss_port_wants` leaves to the CAT) is the CAT's (N4).
- Kept: `rts.hello` and the RTS rule, the decoder, the drain, `op_open`'s clear, Bluetooth.

## Review 1 (#258, at 085d2ecd), as review 2 found them
1, 4, 6, 10: fixed in 260c3c58. 2, 3: fixed for a packet judged KISS while idle; the claim path was open until 29ce081a (N1). 5: 260c3c58 held only the A5 frames; this report said it held the FT-817 ring, which was wrong; the FT-817 bytes wait from 29ce081a (N2). 7: in part (`lost`; the main loop's BYE sets `bye`). 8, 9, 11: answered, unchanged; which HELLOs reach `on_msg` is not checked. 12: `oproto.h`'s take comment fixed in 29ce081a.

## Review 2 (at f5617dc2)
- N1 fixed, 29ce081a. Failed before: test_oproto N1 (lines 1470, 1471), test_byeusb_glue (108-110).
- N2 fixed, 29ce081a. Failed before: test_byeusb_glue (120, 122, 124). Whether the link's later PTT off or BYE then unkeys a CAT key-up is moot for bytes behind a queued BYE; not checked otherwise.
- N3 answered, not changed: a KISS packet after the KISS port's 500 ms idle, after a BYE, can reach the FT-817 parser, as on master for a KISS app that never sent a HELLO. Not tested.
- N4 fixed, 29ce081a. Failed before: test_oproto 1477.
- N5, N6 not changed (a HELLO while the hold is on, or before its decode, goes to the stock parser or the CAT): for the next review.
- N7 not changed. New in 29ce081a: the interrupt now reads `out` (through `Pmr171Oproto_UsbCatWait`); a single aligned word, and a stale value only holds the bytes longer.

## Finding: two route checks fail after the N1 fix
- test_oproto 1427-1428 ("route: BYE+CAT: the CAT's", "FT-817 PTT off after a BYE"): a stock A5 packet claimed during the session, still queued, now sets `other` as the review's fix says, so the CAT frame after the BYE waits for the ring to drain and is lost, as on master. Whether the main loop drains between packets in practice is not known.
- Proposed for the next review, not done (beyond the named fix): on the claimed path, set `other` only for a packet that isn't a CAT frame's start (a KISS frame's first packet starts C0). Tests not changed.
- Residue not in review 2: a packet starting C3 5A is still followed while `other` is set, so a crafted KISS continuation packet starting C3 5A with a BYE in it sets `bye` (the rest stays in the ring until the drain; the claim is then gone while the main loop's session is open).

## Tests (host)
- Before: 260c3c58's oproto.c and glues with 29ce081a's tests (test_byeusb_glue built with `-DOLD_GLUE`, which stubs the missing release): test_oproto 3 failed (N1 x2, N4), test_byeusb_glue 6 failed.
- After, on 29ce081a: test_oproto 2 failed (1427-1428, above); test_byeusb_glue 0 failed; test_cat passed; test_rtsrule 0 failed; test_opports 0 failed; test_kissport 23 checks, 0 failed; test_catptt_glue 0 failed; test_catfreq_glue ok.
- New: `firmware/test/test_byeusb_glue.c` (Makefile `BYEG_T`): the interrupt's loop over a packet, the split at a BYE, the FT-817 hold and its order, clone mode, cut from both glues with awk.
- Not host-tested: the hold's drop at a disconnect, the one-byte path, the races in 6 and N7.
- Not run: the full host suite (the merge-check queue), the firmware build (the coordinator's).

## Defaults and limits
- The FT-817 exception is a whole 5-byte packet: a client writing a byte at a time, or two commands in one packet, after a BYE gets master's behaviour. The FT-817 hold is 64 bytes; more are dropped.
- A BYE with a payload doesn't end the session early (none is sent: `oproto_frame_msg` makes it 8 bytes).

## Radio re-run (R1, R2, R6 on an image with 29ce081a)
1. Run R1, R2 and R6 with the `usb-run-2` runner (frames log on).
2. Expected: every "0x2E after a link session" settle read answered on its first ask.
3. If a first ask is still lost, note whether DTR fell at the port close, and whether the BYE frame in the log is 8 bytes.

## Next
Coordinator: decide the two failing route checks (keep the named fix, or the proposed refinement), then the firmware build, the merge check, the radio re-run. Safety box ticked: the routing decides which USB bytes reach the FT-817 PTT command, so it needs the other maintainer's approval.
