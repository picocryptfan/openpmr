# bye-simple: the first CAT frame after a link BYE (21 Dec 2026)

Branch `bye-simple`, code commit 3eefe079. Replaces the per-packet tracker of #258 (left a draft).
No firmware build and no radio run by this job: the coordinator builds.

## Where the brief's picture differs from the code
- Master holds the port by two things, not one: `op_open` (ours queued or open) and `rts.hello`
  (a HELLO since DTR rose, master `pmr171_oproto_glue.c:150`), and a BYE clears neither. With the
  port left open after a BYE, master gives every later packet to the link until DTR falls or the
  5 s idle close. The radio runner closes the port after its BYE (`tools/usbctl/usbctl.py:554-555`
  on usb-run-2), so DTR fell; there `op_open` alone lost the frame. This branch leaves `rts.hello`
  set at a decoded BYE, as master does: the queue only stops honouring it for routing (`byed`,
  usbq.c `usbq_put`). The RTS rule (`rts.hello` blocks RTS keying until DTR falls) is unchanged.
- "Draining" is not a flag of its own: it is `byed && open`, so it ends when `open` clears.

## Design as built
- `firmware/oproto/usbq.{h,c}`: master's ring, gap marks and `open`, moved out of the glue, plus a
  packet-start mark per byte (written by the interrupt with each byte, so the main loop never
  clears it) and `byed`. Host-testable; the glue supplies the gate, the byte feed and the CAT side.
- Interrupt (`usbq.c:14`, glue `:165`): master's gate. Queued when `open`, when claimed and not
  `byed`, or when the gate wants it (`opq_wants`, glue `:144`: `oproto_link_wants` or
  `kiss_port_wants`, and the CAT not in a stock frame or clone mode). Cat glue `:132`: while
  `open`, every packet queues behind ours, even with a stock frame open, so none overtakes.
- BYE decoded on USB (glue `:946`): `usbq_bye` sets `byed` and marks the next byte as a packet
  start (the rest of the BYE's packet is a fresh packet).
- Main loop (`usbq_pass`, `usbq.c:49`; glue `:1566`): while `byed`, each queued packet goes
  through the same gate as a fresh one (`usbq.c:68`). Wanted: byte by byte to the KISS port and the
  decoder, as master. Not wanted: whole, in ring order, to `Pmr171Cat_UsbHandOff` (cat glue
  `:142`), which runs master's CAT side (`cat_take`, `:154`: A5 A5 to the stock ring, else FT-817)
  with the interrupt masked. The per-pass cap (`port_hold`) still applies.
- `usbq_settle` (`usbq.c:87`, glue `:1576`): when the decoder and KISS port are idle and the ring is
  empty, `open` clears with the interrupt masked (master's rule); from then the interrupt routes
  directly. `byed` stays until a HELLO (glue `:927`) or an unplug (`usbq_reset`, glue `:1612`).
- No byte counters: ring indices are modulo the ring; tick values only as master used them.

## Cost
- CAT bytes behind a BYE act in the main loop's pass that decodes the BYE, not at the interrupt:
  one pass later at most, or the next pass when the frame cap (`MW_PASS_FRAMES`) stops the pass.
  The pass time on the radio: not known (not measured). CAT packets after the drain route as master.
- RAM: one bitmap of 256 bytes (since review-264d a second, `closed`), and since review-264b a 16-bit tick per ring slot (4096 bytes,
  replacing 392 of stamps). Whether it fits, and the flash: not known until the coordinator's build.

## Tests (host)
- `test_usbq` runs the real usbq, decoder, KISS port and the glue's routing, gate, hand-off, FT-817
  buffer, `port_closed`, `link_closed`, `usb_pass` and `Pmr171Oproto_UsbLines` (review-264b N5,
  `test/glue_cut.awk`), at ticks 1000, 2^31 and 2^32: `make build/test_usbq && ./build/test_usbq`.
- 8b1b7f14: test_usbq 130 checks, 0 failed (with its fixes taken out, 4 of its 6 new checks fail);
  test_oproto, test_cat, test_rtsrule, test_opports, test_kissport, test_catptt_glue, test_catfreq_glue: 0 failed.

## Review-264 (42922ddc) and review-264b (0c610065) fixes
- R1: each packet judged and fed at its own arrival (`take_stamp`). R2: `port_closed` calls `usbq_bye`
  for a BYE held at the cap. R3a/R3b: a hand-off is whole or none; a gap tells the CAT side.
- N1: a CAT packet with no room stays queued and the drain stops for the pass (`cat_wait`, `cat_waits`);
  `Ft817Cat_DropPort` drops only the USB bytes past the last whole 5-byte command. Gap marks are taken,
  and the CAT side told, before the hand-off: the cut must go before the next command lands behind it.
- N2: a 16-bit tick per start slot (`at_ms`), exact under 65.5 s behind the newest. N3: `usbq_settle`
  clears a mark at `head` as the queue closes, telling the CAT side. N4: the A5 hand-off needs room for all of it.

## Review-264d fixes (03cb8fd3)
- M1: a close without a BYE (DTR moving, `Pmr171Oproto_UsbLines`; the idle close, `usb_pass`) marks
  the ring at `head` while the queue is open (`usbq_close`, a 256-byte `closed` bitmap); the drain takes
  it as a BYE there, so what follows goes through the gate fresh. Not `usbq_bye` in `link_closed`: a pass
  later, the old session's queued bytes would be judged fresh too; the mark keeps the close's place.
- M2: `usbq_put` returns -1 when none of a packet fits, counted in `drops`; `Pmr171Cat_UsbReceive` acts
  on an FT-817 PTT off in it (`usb_dropped`, flags only; not C3 5A or A5 A5). No diag reports the counters yet.

## Review-264d M3 and Low (8b1b7f14)
- Gap: the idle close marks the head `usbq_pass` read with `rx_ms` (`usbq_close_idle`): a packet after that read is fresh.
- Low 1: `Ft817Cat_DropPort` counts the link's own bytes: 2 serial bytes ahead no longer cut a whole USB command.
- M3, no change: in CAT state the driver takes every whole command each pass (at most 4 bytes stay), a disconnect resets its buffer, and clone mode gives up on its timeouts (cat_driver.c:885, :968): a wait lasts a pass or a clone.
- Low 2, 3, no change: a cut A5 frame is left to the stock parser's CRC, as on master; a BYE already drops the session's PTT (`opctl` `reset`), so the idle close unkeys nothing, an FT-817 key-up included.

## Limits
- A lone `A5` packet behind a BYE goes to FT-817, as master's gate does with no session.
- The cut-command drop assumes 5-byte commands (clone mode, other links' bytes); a CAT wait holds the USB bytes behind it.

## Radio results (22 Dec 2026, head 727ef9f2, before review-264d)
- Build ok, the 8 suites pass (the coordinator's runner). Receive only (`20261222T001244Z-rx9`, local):
  R1 126/126, R2 27/27, 0 retries after BYE (rx-3 had 19); R6 210/234, its 25 failures not this branch's
  (23 are 0x23 reference level, before #254; 2 are 0x24, #266). Review-264c: no rank 1 or 2 finding.
