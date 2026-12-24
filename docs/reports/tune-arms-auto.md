# tune-arms-auto: a short TUNE press arms auto tune at SWR 2.0

Pull request #233 (draft) into `autotune-run` (#168, on #135). Branch `tune-arms-auto` from `origin/autotune-run` 7a7dfe99. No radio.

Why: the owner, 21 Dec 2026, asked that ours work as the stock does: a short TUNE press switches the tuner on and it waits for a high SWR; a long press tunes at once.

## Done

- 719d3603 (code and tests):
  - `PMR171_TUNER_AUTO_DEFAULT` is 20 (SWR 2.0) in `pmr171_tuner_glue.h`; it feeds the store's default (`ui_configuration.c:639`) and the start value (`pmr171_tuner_glue.c:53`). Comments in both headers updated. The library's own default (`tun_cfg_default`) stays off; the glue sets `auto_x100` from 567. 566 (Antenna tuner) stays off by default. The short TUNE press already switches the tuner on or off (`Pmr171Tuner_Key`, glue :293), so nothing else changed there.
  - Aram's first condition, built: `tun_auto_hold` (`tuner.c:783`, field `auto_held`, `tuner.h:241`) makes `tun_auto_want` say no (`tuner.c:795`) until `tun_auto_restart` at the next key-up. The glue's `auto_source_held` (glue :391) holds a key-up while CAT's PTT (`CatDriver_CatPttActive`: our CAT and the FT-817 driver), the app's link PTT (`Pmr171Oproto_PttActive`, PMR171_CAT builds), the CW beacon, the CW text sender, an Olivia send, an APRS send, a digital mode (`DEMOD_DIGI`) or the computer's audio (`TX_AUDIO_DIG`, `TX_AUDIO_DIGIQ`) is active; a hold also drops a pending auto tune (glue :423).
  - Help of 566 and 567 (`settings.c:428-430`) rewritten; 566's no longer says tunes are held off (see Found).
  - panelsim's `stubs.c` gains `Pmr171Olivia_Keyed` and `Pmr171Aprs_Holding` (it builds the tuner glue without those senders).
- 7a2ff161 (docs): the CHANGELOG line and the manual (`04-settings.md`, `05-transmitting.md`, `10-what-it-doesnt-do-yet.md`).

Tests that would fail before the change: test_settings "Auto tune at SWR: 2.0 by default" (the glue defined the default as OFF); test_tuner "a held key-up: no auto tune" and the hold checks (no `tun_auto_hold` before); test_tune_glue "CAT's PTT: held" and the other source checks (no `auto_source_held` before). Not run against the old code: they don't compile there.

## Aram's three conditions (review of #135, `docs/reports/autotune-default.md:43-46` on `origin/autotune-default`)

1. No auto tune after a transmission from CAT, the app, a digital mode or the beacon: built here (above). Choices made that Aram or the owner may want changed:
   - The computer's audio (`TX_AUDIO_DIG`/`DIGIQ`) counts as a digital mode, so SSB voice from a computer also never auto tunes.
   - The app's link PTT counts as the app. Not checked: whether the Bluetooth mic's PTT reaches the radio through `Pmr171Oproto_PttActive` (`pmr171_oproto_glue.c:185`); if it does, a Bluetooth mic key-up never auto tunes either.
   - VOX is held since Aram's point 2 on #233 (6fdb040ba): its tag is not the operator's line. VOX keys only on USB audio, held already.
   - The CW text sender is held as "the app" (it sends text from the link).
2. A message on every link: partly met, not built further. TUNER_STATE goes to every app session on each tuner state change (glue :528-537, `Pmr171Oproto_PushTuner`), so an auto tune's start reaches the app. CAT links (our CAT, FT-817/Hamlib) get nothing: those protocols have no message the radio sends unasked. Whether TUNER_STATE meets "a message", and what to do for CAT links, is a choice for Aram and the owner.
3. The correct power text: met on this branch. The auto tune says "Auto tune, lowest power" or "Auto tune at tune step" from `level_for`, the power it keys at (glue :379, `level_for` :343; fix-133-5), and the long press likewise (glue :306-307; fix-133-14); test_tune_glue cuts both out and checks them.

The 0.25 W floor on the scaled reading (:47): not done here. The glue gets `m->pwr.fwd_w` (`pmr171_meters_glue.c:130`), which Aram's review says is the scaled reading, so a Power meter scale of 500 % or more lets readings from 0.05 W through. #107 (open on 21 Dec 2026) fixes it.

## Found

- 566's help said "Tunes are held off for now: its relays are untested", and the CHANGELOG line said so too, but `tools/build-uhsdr.sh:202` builds firmware-pmr171 with `-DPMR171_TUNER_RELAYS` (master too), so tunes run in that image. I dropped the claim from the texts I rewrote; other docs that may say it were not searched.
- Aram's review of #135 said a default that keys the radio without the operator asking is his call to make. This pull request needs his approval.
- A radio that already has a value saved for 567 keeps it (`autotune-default.md:40`); radios that saved off stay off.

## Defaults chosen

567 default 20 (2.0), as the brief. TUN_AUTO_RUN (4 results in a row) unchanged.

## Checks

On 719d3603: test_tuner 1313 checks, 0 failed; test_settings 6433454 checks, 0 failed; test_tune_glue 0 failed. Full host suite: not run (merge-check queue). firmware-pmr171: not run. A merge check (worktree check-222) had run 20 minutes at 13:49 UTC, past what this job's budget could wait; no build of mine was started or left on the lock.

## Docs out of date

None known beyond Found's first point.

## Aram's review at 140222183 (22 Dec 2026)

Earlier rounds (TX integration review 2; points 1, 3 and 5): `docs/reports/tune-arms-auto-history.md`.

- Point 2 (6fdb040ba): radio_management.c latches the key-up's `tx_by` at the switch to TX (`keyup_by`, TUNE for a
  tune's), kept past the unkey (`RadioManagement_KeyUpBy`). `auto_source_held` asks it first, as an allow list:
  only LINE (the mic's PTT line) and PADDLE arm; OTHER (every plain `Request_TxOn` caller, later ones too), CAT,
  VOX and TUNE are held. The live senders and modes stay, for one that joins a key-up part-way. VOX is now held
  (it was not); VOX keys only on USB audio, which was held already.
- Point 4 (tests f5c3a2cd6, 8853b8a67): test_tuner_glue through the tick, auto on in its own setup (`auto_reset`):
  LINE and PADDLE at SWR 3 give an auto tune after the unkey; OTHER, CAT, VOX and TUNE give none; CAT's PTT
  appearing mid key-up drops `auto_pend`, and the rest of that key-up stays held. test_tune_glue: the predicate
  over the six tags and an unknown one. On 7f3549ab3 (before point 2's code) test_tuner_glue: 102 checks, 8 failed
  (the four held tags, two checks each); on 6fdb040ba, 0 failed. test_tune_glue did not build before (its stub unused).
- Point 6 (7f3549ab3): `docs/stock-firmware.md` shows no armed state; it says no stock tune starts on its own.
  Chosen: the strip's T reads "AT" while auto tune is armed (the tuner on and Auto tune at SWR not off,
  `Pmr171Tuner_AutoArmed`), "T" otherwise; the colour still says off, on, matched or failed. The box keeps AT's
  width either way, so the strip's other items stay put. Tests: test_tuner_glue (armed; auto off; tuner off) and
  test_mainview (`mv_tuner_text`), neither built before. The armed state stays stored, as intended.
- Point 9: a computer on the mic jack, keyed by the PTT line, counts as the operator: the radio can't tell it from
  a mic, so its high SWR arms an auto tune. Said in the glue's comment (6fdb040ba) and the manual (05-transmitting.md).
- Point 7 (the operator's Bluetooth mic): not changed; waits on the owner's answer to question 80. The Bluetooth
  mic keys through a plain `Request_TxOn` (`pmr171_bt_glue.c:174`), so the allow list holds it too: a yes there
  needs a tag of its own.
- Found, not changed: a trigger dropped by a hold mid key-up has used its part (once per part, `tun_auto_want`),
  so the operator's next key-up there gives no auto tune until the dial leaves the match's reach or the band
  changes. test_tuner_glue forgets the part before that case (8853b8a67).
- Tests on 6fdb040ba: test_tuner_glue 102 checks, test_tuner 1428, test_keygate_glue 23, test_tune_glue and
  test_mainview: 0 failed. panelsim (`mainbuild.py --relays`): built, warnings 0. Firmware on 6fdb040ba (`tools/build-uhsdr.sh firmware-pmr171`): rc=0, errors=0, warnings=36, as before.

## Next

Aram's re-review of points 2, 4, 6 and 9; point 7 after the owner's answer to question 80.
