# bye-handoff: the first CAT frame after a link BYE (21 Dec 2026)

Briefs: `bye-handoff`, then `bye-handoff-2` (the #258 review's 12 points). Branch `bye-handoff` from `origin/master` at 81c55f29. No radio, no firmware build.

## Cause (master at 81c55f29)
- Each USB OUT packet goes first to `Pmr171Oproto_UsbReceive`; a packet it takes never reaches the CAT parser. It takes a packet when `op_open` (bytes queued), `rts.hello` (a HELLO's claim, until DTR falls or the 5 s idle close), the decoder is inside a frame, the packet starts C3 5A, or KISS wants it.
- The BYE touches neither flag, so the CAT frame after a BYE goes to the ring, and the decoder skips it: lost, not late (19 times in the 21 Dec USB rows).

## Fix (e1818b6c, then 260c3c58 after the review)
- `firmware/oproto`: `oproto_usb_take`, a tracker of where link frames end in the bytes as the interrupt takes them, with each frame's CRC checked; `oproto_usb_route`, the interrupt's rule: a packet goes to the ring exactly when master's gate takes it, except one that starts a CAT frame (A5 A5; a lone A5 left by a BYE split; a 5-byte FT-817 command not starting C0) after a BYE, while nothing else is open (no frame followed, no KISS or other packet queued, the tracker not lost, no frame gone idle at that packet). A BYE inside a packet splits it at the BYE's last byte.
- The glue: reads the decoder and the KISS port only while nothing is queued, as master; counts bytes queued and taken, so a HELLO decoded after the BYE reopens the claim and one decoded before it doesn't; a BYE the main loop decodes ends the session too; the CAT's USB bytes wait while a BYE is still queued ahead of them (`Pmr171Oproto_UsbCatWait`).
- Kept: `rts.hello` and the RTS rule, the decoder, the drain, `op_open`'s clear, Bluetooth.

## Review points (#258, at 085d2ecd)
1. Fixed, 260c3c58: packets the tracker doesn't follow go by master's gate, and `other` keeps a KISS frame's later packets ours until the ring drains.
2. Fixed, 260c3c58: KISS packets aren't tracked, and the tracker never takes a packet master's gate wouldn't.
3. Fixed, 260c3c58: as 2.
4. Fixed, 260c3c58: only a CAT frame's start leaves the gate, and not when a followed frame went idle at that packet.
5. Fixed, 260c3c58: the CAT glue holds its FT-817 ring and A5 frames while `out` is short of `bye_at`.
6. Fixed, 260c3c58: the decoder and `kp[0]` are read only while `!op_open`; a race, not host-tested.
7. Fixed in part, 260c3c58: a frame failing its CRC (or the decoder in a frame not followed) sets `lost`: no CAT exception until the ring drains with the decoder idle; the main loop's BYE sets `bye` too. A BYE the tracker lost takes effect when decoded, so CAT bytes queued before that are lost as on master.
8. Answered: after a BYE the 5 s idle close comes 5 s after the last link byte; then DTR reads as the CW key with CAT PTT on, as for a CAT client that never sent a HELLO on master. Not changed.
9. Answered: safe side; a HELLO decoded early clears `bye` and master's claim is back.
10. Fixed, 260c3c58: the lone A5 is the CAT's, and the CAT glue sends it the A5 way after a split.
11. Answered: `bye` left set with no session lets only a CAT frame's start out of the gate. Which HELLOs reach `on_msg` is not checked.
12. Fixed, 260c3c58: the interrupt's comment, and the limits below.

## Tests (host)
- 1ee4b34f: `oproto_usb_route` with e1818b6c's rule (the glue's, moved) and `test_usb_route`, 30 checks from the review's Missing list and points 1-5, 7, 10: test_oproto 11 failed (points 1, 2, 3, 4, 5, 7).
- 260c3c58: not run by this job. Its runner (pid 395340, in the job's scratch folder) waits for the merge check running in `check-226` (55 min old at 20:08 UTC), gives up at 20:22 UTC, then builds and runs test_oproto, test_cat, test_rtsrule, test_opports, test_kissport, test_catptt_glue and test_catfreq_glue. Whether 260c3c58 compiles is not known.
- No `usb_bye` binary exists: `test_usb_bye` is a function in test_oproto.
- Not host-tested: the CAT glue's hold and its lone-A5 path, and the race in 6 (no host test compiles the glue's interrupt).
- The 1ee4b34f run was built while a merge check ran in another worktree (`check-226`).
- Not run: the full host suite (the merge-check queue), the firmware build (the coordinator's).

## Defaults and limits
- The FT-817 exception is a whole 5-byte packet: a client writing a byte at a time, or two commands in one packet, after a BYE gets master's behaviour.
- A BYE with a payload doesn't end the session early (none is sent: `oproto_frame_msg` makes it 8 bytes).
- `test_kissport.c:27` models master's gate by hand; the glue now matches it but for the CAT frame after a BYE.

## Radio re-run (R1, R2, R6 on an image with 260c3c58)
1. Run R1, R2 and R6 with the `usb-run-2` runner (frames log on).
2. Expected: every "0x2E after a link session" settle read answered on its first ask; no "answered on try 2" after a BYE.
3. If a first ask is still lost, note whether DTR fell at the port close, and whether the BYE frame in the log is 8 bytes.

## Next
Coordinator: the host tests on 260c3c58 (the list above), the firmware build, the merge check, the radio re-run. The pull request's Safety box is unticked, but the routing now decides which USB bytes reach the FT-817 parser, which can key PTT: whether to tick it is the coordinator's call.
