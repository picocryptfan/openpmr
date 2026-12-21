# R9: why the link's meter and spectrum streams stopped after 5 s

21 Dec 2026. Row R9 of the USB test plan (`tools/usbctl/usbctl.py`, branch `usb-run`) failed at 08:24 UTC on the `sitting-cw` image (test.11): 11 meter and 10 spectrum frames, then nothing for 595 s.

## Cause: the runner, not the firmware

The runner sent nothing after its three SUBSCRIBEs, and the radio closed the idle session after 5 s, as the protocol says it does.

- The frames file, decoded: HELLO at 0.000 s, CONTROL at 0.042 s, SUBSCRIBE state (rate 1), meters (rate 2) and spectrum (rate 2, 256 points) at 0.059-0.064 s, each answered by SUBSCRIBED with the same values. Then METERS and SPECTRUM every 0.5 s, as asked. The last frames were METERS at 4.564 s, SPECTRUM at 4.570 s and METERS at 5.062 s. Nothing came after that, and nothing was sent until the three unsubscribes and BYE at 600.268 s.
- `docs/protocol.md:26`: "A session with no frame from the client for 5 s is closed, as a port closing is: an idle client sends PING at least every 2 s".
- Firmware: `uhsdr/mchf-eclipse/drivers/pmr171/pmr171_oproto_glue.c:1558-1564` closes the session when `rtsrule_idle` finds no frame for `RTSRULE_IDLE_MS` (5000 ms, `firmware/rtsrule/rtsrule.h:18`). `port_closed` then calls `streams_off()` (`pmr171_oproto_glue.c:893-897`), which clears every subscription. The last frame from the client was at 0.064 s, and the streams stopped between 5.062 s and 5.562 s, which fits.
- Runner: `row_R9` (`tools/usbctl/usbctl.py:715-735` before the fix) only pumped reads in its loop. The other link rows send something often enough: L8 passed its 8-hour run with a poll every second.
- The web app keeps its session open. `web/link.js:219-225` sends a PING every 2 s while connected, from `pttTick`. `pttTick` runs from a worker (`web/app.js:432`) or a 50 ms interval (`web/app.js:435`). The app subscribes meters at 5 a second and spectrum at 20 (`web/app.js:147-149`) and never renews them: no renewal is needed, because a subscription lasts until the session ends. It also answers the radio's PING (`web/link.js:159`).
- The protocol already covers this case, so nothing in it changes. The firmware worked as documented, and there is no firmware or `web/` change.

Confidence: high. The frame timing matches the 5 s rule, and the fake radio reproduces the failure (see Tests).

## Fix (on `usb-run`, `ef8408ae`)

- `tools/usbctl/usbctl.py`, `row_R9`: sends a PING 1.5 s after the subscribes and every 1.5 s after that. The protocol asks for at least every 2 s, so 1.5 s leaves a margin.
- `tools/usbctl/test_usbctl.py`, `FakeRadio`: now applies the firmware's idle rule. With no frame from the client for 5 s, the session closes: the link's PTT drops and the streams stop.

## Tests

- I ran `pytest -q tools/usbctl/test_usbctl.py` in `usb-run`, after checking that the soak was over (`pgrep -f '[u]sbctl-soak'` printed nothing) and that the worktree was clean.
- With the fake radio's change and without the runner's fix: 1 failed (`test_r9_streams[None-0]`: "longest gap 15.51 s"), 97 passed, 8 skipped.
- With both, on `ef8408ae`: 98 passed, 8 skipped.
- The 8 skipped are the catsim cases. I did not check why they skip; the earlier usb-run reports note that `firmware/build/catsim` was not built.
- I ran no firmware build, because no firmware changed.

## Re-run (for the coordinator; receive-only, no TX)

From `~/Work/pmr171-wt/usb-run` at `ef8408ae` or later:

`python3 -I tools/usbctl/usbctl.py R9 --run ~/Work/pmr171-re/swd/runs/usbctl/<new folder> --paths link`

This runs for 600 s by default (`--secs` changes it). Add the `--elf` and `--port` the 07:03 run used: `R9.out` does not record them. It passes if both longest gaps are 2 s or less. The frames file should then show a PING out every 1.5 s and the radio's PONG back.
