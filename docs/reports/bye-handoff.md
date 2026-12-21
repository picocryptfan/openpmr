# bye-handoff: the first CAT frame after a link BYE (21 Dec 2026)

Brief: `bye-handoff` (local). Branch `bye-handoff` from `origin/master` at 81c55f29. No radio, no firmware build.

## Cause (master at 81c55f29)
Each USB OUT packet goes first to `Pmr171Oproto_UsbReceive` (`pmr171_cat_glue.c:129`); a packet it takes never reaches the CAT parser.
- The gate is per packet, in the interrupt (`pmr171_oproto_glue.c:150`): ours when `op_open`, or `rts.hello`, or the link decoder is inside a frame or the packet starts C3 5A, or KISS wants it. Taking one sets `op_open` (`:153`).
- `op_open` is cleared only by the main loop (`:1584-1590`), once the ring is drained and the decoder and KISS are idle. A packet that lands before that pass goes to the ring and then to the link decoder (`:1573`), which skips bytes that aren't C3 (`oproto.c` `oproto_dec_feed`): the CAT frame is lost, not late.
- `rts.hello` is set by a HELLO (`:922`) and cleared only by DTR changing, the 5 s idle close (`:1576-1582`) or USB going away (`rtsrule.c` `rtsrule_lines`, `rtsrule_close`). The BYE case (`:938-942`) touches neither flag. So with DTR left high after a BYE, every packet stays ours until the 5 s idle close; with DTR dropped, the window is until the next main-loop pass.
- Which of the two the 21 Dec run hit is not known: the runner closes the port after BYE (`usb-run-2`'s `tools/usbctl/usbctl.py:555`), and whether that close lowered DTR (HUPCL) isn't in the frames log. A reply 1 s later fits either; this change fixes both.

## Fix (e1818b6c)
- `firmware/oproto`: `struct oproto_usb` and `oproto_usb_take`, a pure tracker of where link frames begin and end in the bytes as the interrupt takes them (header, length, then payload and CRC). It returns how many bytes from the start of a packet are the link's: 0, all, or up to the last byte of a BYE (type 3, empty payload, CRC checked), and sets `bye`. After a BYE, the HELLO's claim and `op_open` no longer hold the port: a packet is ours only if it starts C3 5A, continues a frame the tracker has open, or KISS wants it.
- `pmr171_oproto_glue.c`: `Pmr171Oproto_UsbReceive` loops over the packet with it and returns the bytes it took (was 0 or 1); the CAT glue passes the rest of the packet on to the A5 or FT-817 path. `bye` clears when the main loop decodes a HELLO that came after the BYE (byte counts `op_in`, `op_out`, `op_bye_at`, so a BYE queued after that HELLO keeps it), and at USB disconnect.
- Kept as they were: `rts.hello` (RTS keys nothing until DTR falls, the CW key check, the 5 s idle close), the decoder, the drain, `op_open`'s main-loop clear, Bluetooth.
- A link frame after a BYE (a client re-opening at once, same packet or next) starts C3 5A and is still ours.

## Tests (on e1818b6c, host)
- `test_oproto` 0 failed, with the new `test_usb_bye` (19 checks): HELLO then a claimed packet taken; BYE and a CAT frame in one packet (8 bytes taken, the rest the CAT's); BYE then the CAT frame in the next packet (the CAT's); KISS still ours after BYE; BYE then HELLO in the next packet and in the same one; a BYE split over two packets; a frame split over packets with no claim; an idle partial frame dropped; a BYE with a bad CRC ends nothing.
- `test_cat` passed, `test_rtsrule` 0 failed, `test_opports` 0 failed, `test_kissport` 23 checks, 0 failed.
- Before the fix: the new tests call a new function, so they don't build on master; the old gate's answer for the same packets is "ours" by `:150` (`rts.hello` true, or `op_open` still set), which is what these tests check against.
- Not run: the full host suite (the merge-check queue runs it); the firmware build (`tools/build-uhsdr.sh`, the coordinator's). The glue isn't compiled by any host test.
- The five test binaries were built while a merge check was running (pgrep found it after the edits started); they were small host builds, a few seconds, not a firmware build.

## Defaults and limits
- A BYE with a payload (none is sent: `oproto_frame_msg` makes it 8 bytes) doesn't end the session early; it falls back to the old behaviour.
- KISS bytes are fed through the tracker too: a C3 5A inside a KISS frame could make it think a link frame is open, so a CAT packet right after a later BYE would still go to the link. Not seen; not tested.
- `test_kissport.c:27` models the old gate by hand ("as Pmr171Oproto_UsbReceive"); it still passes, but no longer matches the glue after a BYE.

## Radio re-run (R1, R2, R6 on an image with e1818b6c)
1. Run R1, R2 and R6 with the `usb-run-2` runner (frames log on).
2. Expected: every "0x2E after a link session" settle read answered on its first ask, 2 to 9 ms after the BYE as before; no "answered on try 2" after a BYE; the frames log shows one CAT reply per ask.
3. If a first ask is still lost, note whether DTR fell at the port close, and whether the BYE frame in the log is 8 bytes.

## Next
Coordinator: firmware build, then the merge check and the radio re-run above.

## Review fix round (in progress)
- 1ee4b34f: seam `oproto_usb_route` with the old rule, and the review's tests: test_oproto 11 failed.
- Next: the new rule in oproto.c, the glue on the seam, then this report.
