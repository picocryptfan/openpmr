# tuner-relay-image: a test image that drives the tuner relays, the tune refused, and its SWD check

Brief: `docs/briefs/tuner-relay-image.md`. Branch `tuner-relay-image`. Full check needed: the coordinator runs `tools/merge-check.sh`.
The brief names `tools/run.py`; the row is in `tools/swd/run.py` (the file that exists).

## Done
- `709ca10f` `tools/swd/run.py`: row `tuner-relays ELF --label start|on|off`, read only (no halt, no write, no reset), with 9 tests in `tools/swd/test_run.py` (pass, four failures it must catch, four refusals).
- `fea71b54` fork glue `pmr171_tuner_glue.c`: `TUN_TUNE_ON`, 1 only with `PMR171_TUNER_RELAYS` and without `PMR171_TUNER_NO_TUNE`; the long TUNE key (`.allowed`, so CAT's TUNE too) and the auto tune (`auto_pend`) use it in place of `TUN_RELAYS_ON`. Without either flag both are 0, as before. `tools/build-uhsdr.sh firmware-pmr171-tunerrelays`: both flags, then the layout, legacy, EEPROM, NOR and full pin checks (not the saicheck).
- `9a0d8d1c` the row finds `tuning` and `pend_start` as `NAME.lto_priv.N`: the base `firmware-pmr171` ELF lists them so (link-time optimizer); `rly` keeps its name. A name listed more than once is refused.
- `5a29d5ab` `docs/device-runs.md`: the row in the rows table and "Plan: the tuner relays on our image", marked as needing the owner there.

## Expected values and where each comes from
- exp 5 `0x4400`: `expander_startup` row 5 (`firmware/expander/expander.c`); the start-up sequence (the PMR-171 wiring row's `pmr171_startup_seq`, run by `expander_relay_startup` since fix round 6) ends with bits 14 and 10 high (group 2's pulse raises 10) and clears bits 9 and 13, already low. The glue's `latch()` puts the strobe back to rest after each pulse.
- exp 6 `0x5abf` (fix round 3, #113's driver): `expander_startup` row 6 is `0x5ab4`, but the first tick, the tuner off, forgets and pulses all 20 relays to bypass, and each group's nibble keeps the last code pulsed (relay 3 on 15, relay 11 off 11, relay 19 off 10); at `on` with a stored match, the codes of each group's highest moved relay (`trly_exp6`). Selects bits 12 and 14 high, 13 low.
- Only a key-up writes the source codes (`firmware/txswitch/txswitch.c` line 316: `keyed`); no key-up in these rows.
- Relays known `0xfffff` (`TUN_RLY_N` 20); start-up positions `0x0000b` (`TUN_RLY_START`); bypass `0x0000b` too, the same value (the PMR-171 layout in `firmware/tuner/tuner.c` after #124, invert 0; the old `0xffff4` was built from the stock's latched copy, not its wanted positions: `docs/reports/tuner-bypass.md`).
- With the tuner off the start-up sequence leaves the relays at `0x0000b`, which is bypass, so the planner has nothing to move after start-up: no relay clicks (the first tick sees `last_on` 0xFF, and `tun_bypass` wants `0x0000b`). `pmr171_tuner_on` is a saved setting (`ui_configuration.c`), so `start` accepts either state.
- The long TUNE in this image shows "Tune held off: relays untested" (`tun_key_text`); the text is shared with the normal image, so it stays.
- `tuning` and `pend_start` 0 always: the tune is refused in this image.
- `rly` layout: `tun_rly_t` (want, latched, known, then hold/g/prev bytes, pulses, fails): 6 words.
- The row reads our firmware's shadows of the expander outputs, not the chips' pins: the owner's ears check the clicks.

## Checks
- Base `firmware-pmr171` (HEAD `4d45443a` when built, no fork change): rc 0; `.bin` kept as `build/tuner-relay-image/base-fw-i40h7-pmr171.bin`.
- `firmware-pmr171` after the change (HEAD `81a1e83d`): rc 0; layout, legacy, EEPROM, NOR, pins, saicheck and the negative tests ok.
- Byte compare of the two `.bin`: 13 bytes differ, all inside the strings the build stamps in: the fork commit (`PMR171_FORK_COMMIT`, `git rev-parse --short=8 HEAD`, 7 of 8 characters) and the build time, twice (3 characters each). Every other byte is the same: the normal image's code and data are unchanged.
- `firmware-pmr171-tunerrelays` (coordinator's run, third try; the first gave up on the build lock): rc 0, warnings 36 (as the normal image), errors 0; layout, legacy, EEPROM, NOR and full pin checks ok. Its ELF lists `rly`, `tuning.lto_priv.0`, `pend_start.lto_priv.0`, `pmr171_tuner_on` and `pmr171_expanders` (28 bytes) once each, the names and sizes the row needs.
- `tools/swd` tests `-k "tuner_relays or symbol"`: 23 passed on `9a0d8d1c`.
- On `81a1e83d`, under the build lock: `make -s -j8 -C firmware check test` exit 0; full `tools/swd` pytest: 354 passed in 292.94s (0:04:52).
- `66ce37f1` merges `origin/master` (10 commits, 0 conflicts, docs only).
- Full check needed: the coordinator runs `tools/merge-check.sh`.

## Fix rounds 1-4 (16-18 Dec 2026), in short
- Round 1 (aramder's review; `docs/briefs/fix-relay-image.md`): `52c3f0f8` refuses every key-up in the relay image (`PMR171_TX_REFUSE_ALL` under `PMR171_TUNER_NO_TUNE`; `CheckTx`, `DmrPtt`); host test `test_txp_glue_relays`, 6 refusals, fails to build on the base glue. `ee22f959`: the SWD row reads our record, not the relays, so clicks are the proof; tuner off pulses all 20 relays. Image built on `053cc173`, `Pmr171TxPolicy_RxOnlyRefuse` in the ELF.
- Update to master (`38d7b87a`, 258 commits, one conflict in `tools/swd/test_run.py`, both sides kept): row 2's bytes stand (exp 5 `0x4400`, exp 6 `0x5ab4`, start `0x0000b`); bypass is now `0x0000b` (#124). No new key-up path around `Pmr171TxPolicy_CheckTx`.
- Round 2 (must check): `5cc37e24` adds step 7 to Tuner plan row 2 in `docs/device-runs.md`, and the row fails unless it passes; `77320853` says the record is ours and the must check decides the row. The check: the radio's SWR, and the owner's meter's watts and SWR, at the lowest power step on one ham-band frequency through the owner's antenna and external ATU; the stock just after power-on as the reference, then our driver's bypass after start-up and after the tuner on then off. Margins (my defaults): SWR within 0.2 of the stock's, watts and the meter's SWR within 10 %. It runs on the normal image with #113's driver, each key-up with the owner there and their OK. Second choice: continuity across a relay's contacts, radio off (needs a trace first).
- Round 3 (`435f613e` merges #113 at 060d18a3, one conflict in `Pmr171Tuner_Key`): `e9618249` sets `TRLY_EXP6` to 0x5ABF (the first tick's recall pulses every relay, leaving the last code in exp 6); step 2 says all 20 relays click just after start-up and on any band change with the tuner off.
- Round 4: `b297b4fd` step 5 uses a band with no stored match (a stored match switches the tuner on, so `--label off` would fail); `8deafefb` the row reads 9 words of `rly` and fails on `rly.failed` 1 or 2 at every label, and refuses an ELF whose `rly` is under 36 bytes.

## Device steps (the owner at the radio, no key-up but step 7's)
1. `docs/device-runs.md`, "Plan: the tuner relays on our image", row 2: listen for clicks; step 5 on a band with no stored match.
2. Step 7, the must check above, waits on #113's driver fixed and an image built from it.

## Fix round 5 (fix-26-5, 18 Dec 2026; the whole-diff review's M3, L4, L5)
- M3 (`b2140acf`): the relay coils are a row keyed by model and variant (`tun_layout_t.rly`, `rly_pmr171`), and the pulse's bus steps come from `expander_relay_wiring(model, variant)`. No row: no relay pulsed, tunes refused. test_tuner's `test_rly_rows` and test_expander's per-group pulse comparison show the PMR-171's bits unchanged. `tun_rly_t` is 40 bytes (`map` after the 9 words `run.py` reads).
- L4 (`157b1353`): panelsim scene `rlytx`, no relay pulse in TX; it passed at once (not shown to fail with the rule undone). L5 (`b2140acf`): the hold's comment.
- Checks on `b2140acf`: `firmware-pmr171` and `-tunerrelays` built, layout ok; test_tuner 1062, 0 failed; test_expander all pass; panelsim 136/136 on `157b1353`.

## Fix round 6 (fix-26-6, 18 Dec 2026; round 5's leftovers)
- `de831942`: the start-up relay sequence is the model's own. `exp_relay_wiring_t` gains `startup`, `n_startup` and `rest_low`; the PMR-171 row holds the stock's sequence (`pmr171_startup_seq`, the old `tuner_startup_seq`) and bits 9 and 13. `expander_start_ms` no longer pulses; the new `expander_relay_startup(ex, w, wait_ms)` runs a row's sequence, and nothing for no row or a row with no sequence. A failed write marks row 5 not started.
- Where it runs moved: the model and variant are only known after `expander_start_ms` (variant A is read through row 0, the saved model from the EEPROM), so `Pmr171Expander_Init` runs it after `rfp_board_identify`, keyed by `pmr171_board.model` and `.a` as the tuner glue is. It used to run inside the start, after row 6 and before row 7's writes. An unknown board now pulses nothing at start-up. A failed relay start-up adds row 5 to the failed mask and the board is identified again, as before (the mask was then an input to the identity).
- Same bits on the PMR-171: test_expander's `test_startup` compares the bus log of `expander_relay_startup(PMRW)` entry for entry with its model of the stock's sequence (`build_relay_seq`, unchanged), plus NULL row, no-sequence row and model 7 pulsing nothing, and a failed write giving `EXP_IO` with row 5 not started. Before the change the start's own log held the sequence, so the new "nothing after the start" check fails there.
- `a589eb9d`: `run.py`'s comment says the 36 bytes read are the 9 words up to `tries`/`failed`, and the last 4 of 40 are `map`, not decoded. 36 stays: `trly_symbol` wants at least 36 bytes, and nothing in the row needs `map`.
- Panelsim's stub row (`tools/panelsim/main/stubs.c`) names the new fields (no start-up there).
- Device effect not checked: the relays now click after the EEPROM and variant reads, not between rows 6 and 7. Step 1 above covers it.
- Checks on `de831942` (code as `a589eb9d`): the 19 host tests that link `expander.c`, and test_tuner (1062 checks, 0 failed), all pass. `firmware-pmr171` through `tools/build-uhsdr.sh` on `a589eb9d`: no error lines in its log, layout ok, eeprom ok, bool order 0 failing; its exit status was not captured.
- Not run (call budget): the panelsim tuner scenes (`tools/panelsim`, relay elf), owed since `stubs.c` changed; the firmware path change has no device run.
- Next: the panelsim relay scenes, then aramder's re-review of #26.

## Fix round 7 (fix-26-7, 18 Dec 2026: review-26-6 point 2)
- Code 4b9eaa77. `expander_t.relays_set` is set only when `expander_relay_startup` runs a row's whole sequence with every write acked (cleared by `expander_start_ms` and at each call); `expander_relays_set` also needs rows 5 and 6 started. The tuner glue calls `tun_rly_startup` only on it, no longer on "rows 5 and 6 started". The start-up step moved from the glue into `rfp_relay_startup` (firmware/rfpath/rfp_relays.c, in the fork's Makefile) so a host test runs it; the PMR-171's bus bytes are unchanged.
- Choice: a board made known later by the owner's answer (`Pmr171Expander_ApplyAnswer`) runs no sequence; its relays stay not known until the next start-up. Simpler and safe: no relay pulses at run time outside a tune or recall, and none near TX. The code differs from the brief's "stays in bypass and refuses tunes and recalls": a relay not known is pulsed at the tuner's first move (tuner.h, `tun_rly_t`), so a recall sets every relay, as after a failed sequence.
- Tests (4b9eaa77): test_expander's new `test_relays_known` (normal start-up known; unknown board then IS171 or OWNRISK answer never known, no bus bytes; failed sequence not known, board unknown, answer refused; a later failed sequence clears it) passed; test_tuner, test_board, test_rfp_startup, test_txpath, test_rfpath, test_exp4, test_tune, test_eepromcal, test_bandfollow, test_txp_glue, test_txp_glue_relays passed. No host test compiles the tuner glue. No before run: the tests use the new function.
- `tools/build-uhsdr.sh firmware-pmr171`: exit 0. panelsim: 136/136 scenes (rly* and tun* included); its stub gained `expander_relays_set` and the relay scenes set the flag as after a sequence that ran. Out of date: tools/panelsim/README.md line 48 ("start both relay expanders" now also sets the flag).
- Not changed: review-26-6 point 1 (row 7 before the sequence; the stock's order not known).
