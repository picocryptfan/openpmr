# ctl-tune: start and stop a tune from the app (job 5c, part of #237)

Branch `ctl-tune` from master 642cfbdf. No radio. Pull request: draft, "Link: start and stop a tune from the app (part of #237)".

## Checked first: does the link's KEY reach TUNE?

No. KEY's key ids map to panel codes in `key_code` (`pmr171_oproto_glue.c:604-615`): digits, MODE, BAND, RF, BW, AF, PA, MENU, UP, DOWN, LEFT, RIGHT, KNOB. TUNE is code 14 (`firmware/uikeys/uikeys.c:230`, UK_TUNE) and has no id, so a KEY of TUNE gets ERROR 3 (`:765`); short and long alike. The radio's own TUNE: short `Pmr171Tuner_Key(0)`, long `Pmr171Tuner_Key(1)` (`pmr171_uikeys_glue.c:951-952`). CAT already calls `Pmr171Tuner_Key` directly (`pmr171_cat_glue.c:524`).

Auto tune (#233, `tune-arms-auto`): its trigger runs only on a normal TX, `!ts.tune && pmr171_tuner_on && rd_new` (`pmr171_tuner_glue.c:520` on that branch); a tune keys with `ts.tune` set, so an app's tune never feeds the auto trigger. Its source hold (`auto_source_held`, :391) covers the link's PTT; TUNER_CTL is not a PTT.

## Done

- 627ab436 (code): TUNER_CTL (0xA7, protocol 1.7, cap bit 23), u8 action 0 stop, 1 start. Start needs control (so the "USB control" setting applies through the link's control gate, `oproto.c` `oproto_needs_control`); stop needs none, as SAT_CTL. `oproto_tuner_ctl_key` (oproto.c) picks the radio's press: start with no tune running is the long press, stop with one running is the short press (which stops it); start while tuning and stop with none running do nothing (the press would stop the tune, or switch the tuner off). The handler (`pmr171_oproto_glue.c`, case OP_TUNER_CTL) calls `Pmr171Tuner_Key` as the panel does, so the tune has the long press's checks by the same code, and answers TUNER_STATE as it stands; the start, refusal and end follow as TUNER_STATE pushes. ERROR 1 when the radio has no tuner. Codecs: C, Python (`pmr171/pmr171/oproto.py`), JS. App: Tune and Stop tune buttons and a tuner line on the Settings page (`web/index.html`, `settings-ui.js`), shown with cap bit 23; `link.js` keeps TUNER_STATE (`tuner` event) and gains `tune(start)`; `settings.js` gains `tunerText`.
- 75550c6c, 2494adfd: the shared vector `tuner_ctl` through the Python generator.
- 0577c6b4 (docs): `docs/protocol.md` 1.7, the TUNER_CTL row, cap bit 23.
- Tuner glue (`pmr171_tuner_glue.c`) not touched, so this meets none of #226, #227, #231, #233, #135 there. It meets any open pull request that changes `pmr171_oproto_glue.c`'s dispatch near OP_KEY, `oproto.h`'s type list or `OPROTO_MINOR`, or the vectors (not checked which).

## Defaults chosen

- Version 1.7 (the brief). Tests that named the version were moved to 7: `test_oproto.c` t_update, `web/test/power-step.test.js`; JS vector counts 125 to 126.
- The radio's panel shows no text for an app's tune (CAT does the same); the tuner icon and TUNER_STATE show it.
- A refusal inside `tun_key` (TX on, a sweep, relays held off) changes no state, so it shows only as the state staying as it was: not reported to the app.

## Checks (on 2494adfd)

- test_oproto: 126 good vectors, 0 failed (fails before: no OP_TUNER_CTL, no `oproto_tuner_ctl_key`).
- `node --test web/test/`: 334 tests, 334 pass (new `web/test/tuner-ctl.test.js` fails before: no TUNER_CTL, no `tunerText`).
- `pmr171/tests/test_oproto.py`: 21 passed, 1 failed: `test_keys_hop_noise_wefax_round_trip`. Not fixed (budget); cause not read. Likely tied to adding the vector to that test's 1.4 list, not checked.
- No glue-path host test beyond the press choice: the OP_TUNER_CTL case in `pmr171_oproto_glue.c` is not built on the host.
- firmware-pmr171: not built. A merge check was running (2 `tools/merge-check.sh` processes at the last look); no build of mine started or left on the lock. text, data, bss: not known.

## Radio rows (for the coordinator)

1. Receive: app connected with control, Settings page: the tuner line shows the TUNER_STATE the radio pushed (state, band, last end).
2. Receive: Stop tune with no tune running: answered, the tuner stays on or off as it was.
3. A tune key-up, on a ham band at the lowest power, under the project's TX rules: Tune; the line goes to tuning, then matched or an end reason; Stop tune part-way stops it ("stopped").
4. Tune without control: the app says to ask for control; with "USB control" off the USB port gets no control.

## Next

Fix `test_keys_hop_noise_wefax_round_trip` (read its assertion: `cd pmr171 && python3 -m pytest -q tests/test_oproto.py -k wefax`), then build firmware-pmr171 through `tools/build-uhsdr.sh` once no merge check runs.

## Review of fd15a101 (review-241), fixed in 6773561c

1. Medium, fixed: a tune a link started now ends when that link has no control (port closed, taken back, LEFT, timed out), as its PTT does. The tuner glue keeps the tune's source (`tune_src`: the link's port, or the radio's own key); `Pmr171Tuner_Stop(port)` stops only that port's tune; the oproto glue calls it in `port_closed` and, each poll, for every port not in control (`tune_owner_check`). A tune from the radio's key, CAT's `CAT_CTL_TUNE` included, runs on. Tests: `test_tune_glue` (t_stop) and `test_linkkeys_glue` (tune_owner_check); both cut the new functions from the glue, so they don't build without the fix. Not done: CAT's own tune still outlives a CAT session (CAT has no session).
2. Low-medium, fixed: an app's stop goes to `Pmr171Tuner_Stop(PMR171_TUNE_ANY)`, which also cancels a start not yet taken up (`start_req`), and with nothing running does nothing (no press, so never the tuner on or off). Test: t_stop. Not host-tested: the `OP_TUNER_CTL` case in the oproto glue itself.
3. Low, fixed: Python `needs_control` and JS `needsControl` say a TUNER_CTL start needs control and a stop doesn't; JS now has the SAT_CTL and SSTV_SEND stop rule too, as Python had. Tests: `test_oproto.py`, `tuner-ctl.test.js`.
4. Low, fixed: a start refused at once answers ERROR 7 (the radio sending, an SWR sweep running) or 9 (the relays not yet tested) instead of TUNER_STATE; a start the tick takes up and refuses forces a TUNER_STATE push even when nothing changed (`push_again`). `docs/protocol.md`'s 0xA7 row says so (in the same commit as the code, not a docs commit of its own). Not host-tested.
5. Low, fixed: Python and JS refuse action above 1 with BAD_VALUE when decoding; two shared vectors (`tuner_ctl_action`, `tuner_ctl_short`) run in C, Python and JS. Python's encode checks no type's values (it checks as it decodes), so it still sends action 2: left as for every other type.
6. Info, fixed: the Tune button's tooltip names the band's stored match.

Tests on the tree committed as 6773561c: test_tune_glue 0 failed; test_linkkeys_glue ok; test_oproto 0 failed (126 good, 154 bad vectors); pytest test_oproto.py 22 passed; node --test web/test/ 333 of 334, the one failure (stockbackup.test.js, "reads all 1000 channels", untouched here) passed on its rerun alone. Firmware build (`tools/build-uhsdr.sh firmware-pmr171`): not run in this job (call budget); text, data and bss not known until the coordinator's queued build of this branch.
