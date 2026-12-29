# side-lows: VFO B's sideband, the mic's PTT as a send ends, the dial and CW, a channel's filter

29 Dec 2026. Branch `side-lows`, from master 2ed3b7d9f. Host tests only: nothing here was tried on a radio, and no firmware was built by this job.

## 1. Two VFO modes in one CAT frame (`8d16c5ffe`, `e896ceb3a`, `eab478d7d`)

- Hamlib sends both VFOs' modes in every frame. A side a program names for the other VFO is now noted, with its band, and held at the program's swap. The VFO it left is noted too, so swapping back gives that VFO its own side.
- With none named for the other VFO, the side held stays over a swap, as before (131,072 orders in `test_modeset_glue`, unchanged).
- What ends a side noted: a band change, a mode or a swap by hand, a channel, another band, or VFO B set to something else since.
- Finding 3 goes with it: the radio keeps the mode codes the program last sent or read. A code for VFO B that is only the one the program already had is no set of VFO B, so the mode set after a band move is held.
- A frame that repeats VFO B's side exactly as the radio reports it can't be told from one sent along. It counts as a set of the VFO in use, as before.
- A side noted for VFO B and held at a swap isn't saved as the user's pick.
- Tests: Hamlib's frames in 236,196 orders, 550,673 looks at a named side, 0 wrong; the review's case; ten ways for the note to end or stay. The review's three missing tests are in `test_catfreq_glue`, `test_setstate_glue` and `test_modeset_glue`.

## 2. The mic's PTT as a send ends (near transmit, `ed0fbd9ee`)

- It still held for the mic. A press more than 150 ms after a send's end, while the send's own TX was still up (a closing tone, a CW break, the switch to receive), keyed the radio.
- Now such a press is that send's stop and keys nothing until let go: the panel key's rule since 361596141. A Bluetooth mic and a USB keyboard ask the same function, so they follow it too.
- It only takes key-ups away. A press after receive is back, 170 ms or more after the end, keys as before.
- The old row in `test_pttstop_glue` held the fault as right ("as before this fix": keys from 140 ms on, whatever TX does), so it is replaced by a stricter one: 9 senders, 4 ways to end, 11 lengths of the switch, each millisecond. Please look at that change in the review.

## 3. CW and 7.030 MHz (`6f9aeae33`: a test, no change to the radio)

- One cause found, already mended on 22 Dec (`40e7c9b38`): the FT8 tile keeps the mode and frequency from before it, and picking CW inside FT8 put that old frequency back. No firmware source sets 7.030 MHz; it was the frequency the radio had before. That this is what was seen that one time is not known.
- Walked, with 7.030 MHz in CW planted in both VFOs' band memories and the digital modes' last dials: the MODE key or list, UHSDR's next mode, CAT 2 and 3, Hamlib's frame, FT-817 CW and CW-R, a tap in the app, the link. From every mode, on 5 dials, straight, after the FT8 tile (twice), after MENU held, after a restart. The dial never moved.
- Goes to a kept frequency on purpose: MENU held out of FT8 (the owner's choice, 23 Dec), a band key, the A/B swap, a channel, leaving a channel for the VFO.
- Read, not walked in this test: a channel, a scan's end, the tuner's CW carrier. The test stands in for UHSDR's mode change; the real one moves the dial only by the CW pitch, with its own setting on.
- If it is seen again, what settles it: the frequency and mode before FT8 was opened, the keys pressed, and `df.tune_new` with both VFOs' band memories read over SWD before and after.

## 4. A channel's filter (`df76d9224`)

- Cause: a channel with no filter of its own took the mode's last used one, and that was the filter of the channel before it. By the knob from an FM channel with a narrow filter it came up narrow, by its number from the VFO wide.
- Now it takes the VFO's filter for that mode, however it is entered. A stored filter its mode doesn't allow counts as none. A width turned on one channel no longer follows to the next.
- `test_chanui_keyed`: 4 channels, 7 ways in, from the VFO in FM and in USB: one filter each.
- Left: while a scan runs, a channel is heard with its mode's last used filter, not its own. Its own is set when the scan stops there.

## 5. The app's CW text while a scan runs: not started

Next: refuse it in `pmr171_cwtext_glue.c` or its caller in `pmr171_oproto_glue.c`, on top of #501 (which changes the same file and refuses the CAT text there), with a refusal the app can name. A new refusal code needs a number from the coordinator.

## Checks

- On `eab478d7d`, the last code commit: `test_modeset_glue`, `test_catfreq_glue`, `test_setstate_glue`, `test_pttstop_glue` (4,923), `test_chanrecall_glue`, `test_modekey_glue`, `test_chanui_keyed`: 0 failed.
- On `e896ceb3a` (only a test changed since): ARM syntax (dev), 11 files, 0 with errors.
- On the working tree of parts 1 and 2 before their commits, not again since: `test_cwside`, `test_uikeys` (13,544), `test_pttover` (1,939), `test_pttend` (9,739), `test_usbkbd` (473), `test_btcat` (14,478), `test_btmod`, `test_cwstop` (78): 0 failed.
- Broken copies: 26 caught. One not caught and, by reading, no different: a hand's swap that takes the noted side, since `sb_at` drops it in the same call. One guard no copy could show a use for is taken out.
- No new setting, id, permission or dependency. One new static, `cat_kept_m`, listed as open in `tools/devpeek-secrets.txt`.
- Not run: the full host suite, the drawn screens, a firmware build (queued).

## On a radio, when there is one free

1. SSTV through Hamlib: A on 14.230, `V VFOB`, `M LSB 0`, `V VFOA`, `V VFOB`: B is on LSB, A on USB.
2. Channel 1 FM with a narrow filter, channel 2 FM with none: 2 by the knob from 1, then by its number from the VFO: the same width.
3. With the owner there: the mic's PTT pressed as an FT8 send ends: receive, "stopped: let go, then press to talk", and the next press keys.
