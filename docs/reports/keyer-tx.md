# keyer-tx: the voice keyer's TX glue (report)

Brief `keyer-tx` (the coordinator, 19 Dec 2026), design job 2 of roadmap 40, with the coordinator's scope addition: the six points of the #164 review. Branch `keyer-tx`, stacked on `keyer-core` at 14386f45. Code: b75dc88e.

## Built (b75dc88e)
- `drivers/pmr171/pmr171_keyer_glue.c`, `.h`: each send and each loop repeat is `kg_key`, which checks the mode (SSB, AM, FM, either sideband), the voice path (not FreeDV or USB IQ; AM and FM need frequency translation), `Pmr171TxPolicy_Check`, UHSDR's TX disable and the other TX sources first, ends MUSIC, then calls `RadioManagement_Request_TxOn`. So `Pmr171TxPolicy_KeyUp` and `Pmr171TxProtect_KeyUp` run in `RadioManagement_SwitchTxRx` as for the mic. A refusal ends a loop and keeps its reason (`Pmr171Keyer_Refused`, and the policy's own reason).
- Hold: `Pmr171Keyer_Holding` joins the PTT handler's chain (radio_management.c, the line with `Pmr171Aprs_Holding`). FT8's `other_holds` and APRS's `env_other` now count a keyed clip, so neither keys over it.
- Audio: one hook in `TxProcessor_PrepareVoice` right after the mic's fill (tx_processor.c, `TxProcessor_AudioBufferFill`), so the clip goes through the TX EQ, the compressor and the ALC; the mic gain doesn't scale it. Silence from the key-up until TX is on, and from the end until TX is off. The first clip sample is read only once TX is on.
- `firmware/keyer/keyer_up.c`, `.h`: the 8 to 48 kHz interpolator, 6 phases of 10 taps (Kaiser-windowed sinc, 3.7 kHz, beta 6). From the design script: flat to 0.01 dB at 300 Hz-2 kHz, -1.25 dB at 3 kHz, -38.6 dB at 5 kHz, -68 dB or lower from 6 kHz.
- Stops: a panel key pressed after the keys were all up (the key that started a send doesn't stop it), the mic PTT, another source's TX (its TX and audio are left to it), a mode change, TX dropped (the protection's latched reason tells the TX timer from a trip: new `Pmr171TxProtect_Latch`), the request not taken in 1 s, the core's own limit, `Pmr171Keyer_Stop`. All unkey through `RadioManagement_Request_TxOff`.
- RAM clip area: a 16,000 B static buffer (4 s), filled by `Pmr171Keyer_Fill`, a stand-in for recording. Nothing in the image calls `Send` or `Fill` yet (keyer-ui will). Never keys at power-up or after a reset: the area starts empty.
- Under `PMR171_RX_ONLY` there is no clip area and no send code; `Send` returns refused (receive only).
- `Pmr171Keyer_Tick` runs in the main loop beside `Pmr171Aprs_Tick`.

## The #164 review points (core changes on this branch, so #164's approval stands)
1. The unkey waits until the clip is played out: `keyer_tail_set`, silent samples the audio path must read after the clip before `done`. The glue sets 160 (20 ms): the interpolator's delay (30 samples at 48 kHz) and the audio blocks in flight. Test: still keyed one tail sample short, unkeyed once at the last; in the glue test the clip's last loud sample is at 47,990 or later and 900 or more samples go out after it.
2. The audio starts only when TX is on (glue, as FT8). Test: a key-up that takes 300 ms reads no clip sample before TX is on, then sends all of it at full level from its first 50 ms; in the core, 1 s keyed with no read leaves the position at 0.
3. `state` is volatile and written last in `begin`, after `atomic_signal_fence`. Test: a `_Static_assert` that `state` is volatile, and a fresh send after a stop mid-clip plays the clip's first 160 samples again.
4. The core's own limit: the clip's length plus `KEYER_KEY_SLACK_MS` (2 s), TX timer on or off, as `KEYER_WHY_LIMIT`. 2 s, not the review's 1 s example, because the glue allows a key-up 1 s to show TX on. Test: keyed 1 ms short, unkeyed at the limit across the clock's wrap, the loop ends there; in the glue test an audio path that skips the hook unkeys at 3 s.
5. The length is checked in `begin`, so every send of a loop, and the glue updates the limit from the TX timer setting each tick. Test: the limit cut to 99 ms in the gap refuses the repeat before its key-up (`KEYER_WHY_TX_TIMER`); the glue's limit follows TOT set to 40 s during a loop.
6. SPDX lines on `keyer.c`, `keyer.h`, `test_keyer.c`; `make check-keyer` now fails on a keyer file without one.
- Left as they are: the loop's 99-send limit and how the cap counts (Q53, the owner's).

## Defaults chosen
- Recommended answers to Q49-Q55 (no answer yet): clips in RAM, through the EQ and compressor, any key or the PTT stops, the cap counts sends with the first included.
- `PMR171_KEYER_GAIN` 1.0: a clip's int16 sample enters the TX chain as a mic sample at a mic gain of 1. The level on air is not known until a radio run (keyer-radio).
- `PMR171_KEYER_BYTES` 16,000, `PMR171_KEYER_KEY_MS` 1,000 (as APRS), `PMR171_KEYER_TAIL` 160.

## Tests on b75dc88e (host, the brief's own; no full suite)
- `test_keyer_glue` (new): 118 checks, 0 failed. Through the real TX policy (`firmware/txpolicy`): TX lock and a frequency the regional range refuses both refuse the clip up front with no key-up; TX disable, CW, no voice path, another source, PTT down and MUSIC refuse it; LSB and FM are sent. The key-up refused by the protection, and a request never taken (ends at 1 s). Each stop mid-clip (key, PTT, app stop, mode, TX timer, SWR trip, another source) unkeys once and never keys again in 30 s. Loops: 3 sends then the cap; a repeat after a latched trip refused at the key-up; TX lock set in the gap refuses the repeat before it asks; a trip mid-clip ends the loop; PTT in the gap stops it. Level 1 kHz within 0.3 dB, 1,000 zero crossings in 0.5 s (rate), images at 7 and 9 kHz below -60 dB.
- `test_keyer`: 113 checks, 0 failed (97 before, 16 for the review).
- `test_send_glue` 72 and `test_aprs_glue` 88, 0 failed (both compile the changed FT8 and APRS glue). `make check-keyer`: exit 0.
- Firmware through `tools/build-uhsdr.sh` on b75dc88e: `firmware-pmr171` rc=0, errors 0, bank 1 106,464 B free, RAM (bss) 639,088 B; `firmware-pmr171-rx` rc=0, errors 0, bank 1 184,596 B free. All their layout, EEPROM, NOR, pin and legacy checks ok. 36 warnings each; the one in a file this job changed (ui_driver.c:6390, `samples` unused) is not in its lines.

## Not done, not known
- No radio. The clip's level on air, the tail's length against the radio's own audio latency, and the RAM the 16,000 B area costs beside the image's other use are for keyer-radio.
- Docs: `docs/` names no keyer yet; none made out of date. No dependencies or permissions changed.

## Review-165 fixes (2a3d018d, test stub 2nd commit below)
From `review-165` on #165. Each test was checked by undoing its fix in a copy of the glue and running
`test_keyer_glue` on it (a script, `KEYERG_SRC=` the copy): every undo failed 1 or 2 named checks.
1. Any PTT stops a clip: `Pmr171Ptt_Press` (cwtext glue) calls `Pmr171Keyer_PttPress`, which only sets a
   flag: `Pmr171Ptt_Press` runs in the PTT and paddle EXTI interrupt (uhsdr_main.c), so the stop
   (KEYER_WHY_PTT) is taken at the next Tick; when the pressing source holds TX it is left to it. A
   correction to the review: Bluetooth PTT was already in `env_other`, through `CatDriver_CatPttActive`
   (pmr171_cat_glue.c), so it stopped the clip as "another source" one tick later; with this fix undone
   the test shows why 7 (OTHER) where PTT is wanted, and a press with no hold (the dit paddle) didn't stop it.
2. Another source taking TX in the unkey: `if (ph == G_OFF && env_other()) { ph = G_IDLE; aud = 0; }` in
   Tick, as the review gave it. Checked for a stop in GAP too: there keyer_stop doesn't unkey, and this
   line still hands that source the mic (its own test).
3. `env_other` = the old sources (`env_src`) or `Pmr171Tuner_Busy()` or a running SWR sweep
   (`Pmr171SwrSweep_State()`, `sws_running`). A loop sees either in its gap, stops (OTHER), never asks.
4. Reasons: new `PMR171_KEYER_R_PROTECT` (last in the enum) with `Pmr171Keyer_RefusedTxpr()`. kg_key asks
   the protection's key-up answer up front (`Pmr171TxProtect_KeyUpAnswer`, new: `txpr_keyup`, nothing
   marked); a request gone with no TX takes the protection's answer or latch, then the policy's, before
   R_NO_TX. Keys: the keys down at Send are remembered one by one (`held`); any other key stops it, and a
   starting key stops it once let go and pressed again.
5. Tests (`test_keyer_glue`): the stub latch now clears 500 ms after its last key request, as
   `TXPR_RELEASE_MS`; `off_ticks` gives a TX off that takes ticks and that a PTT request cancels. New:
   Bluetooth PTT mid-clip; a press with no hold; a press while idle; the unkey's wait (silence, Send
   EBUSY); CAT PTT in the unkey and in a gap; a tune and a sweep in a gap; the latch clearing; a repeat
   refused in the key-up and one refused up front (HIGH_TEMP); a second key with the first held.
   Changed: "the repeat after a trip is refused" expected R_NO_TX with a latch that never cleared; it now
   checks the latch clears and the repeat keys up, as on the radio. `test_cwtext_glue` gained an empty
   `Pmr171Keyer_PttPress` stub (link only).
- Tests on 2a3d018d: `test_keyer_glue` 152, `test_keyer` 113, `test_cwtext_glue` 322 and rx 1, 0 failed;
  `make check-keyer` built. Firmware builds: see the hand-back (started on 2a3d018d).
- Open, for keyer-ui (the owner's call): a loop has no overall time limit; each send is a fresh key-up,
  so the TX timer never trips across a loop (up to 99 sends of 4 s, gaps of 1 s or more).
- Not tested on the host: that `Pmr171Ptt_Press` calls the keyer (no test builds both glues together).

Next: `keyer-ui` (the app, the sends' callers), then `keyer-radio`.
