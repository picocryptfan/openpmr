# tuner-relay-image: a test image that drives the tuner relays, the tune refused, and its SWD check

Brief: `docs/briefs/tuner-relay-image.md`. Branch `tuner-relay-image`. Full check needed: the coordinator runs `tools/merge-check.sh`.
The brief names `tools/run.py`; the row is in `tools/swd/run.py` (the file that exists).

## Done
- `709ca10f` `tools/swd/run.py`: row `tuner-relays ELF --label start|on|off`, read only (no halt, no write, no reset), with 9 tests in `tools/swd/test_run.py` (pass, four failures it must catch, four refusals).
- `fea71b54` fork glue `pmr171_tuner_glue.c`: `TUN_TUNE_ON`, 1 only with `PMR171_TUNER_RELAYS` and without `PMR171_TUNER_NO_TUNE`; the long TUNE key (`.allowed`, so CAT's TUNE too) and the auto tune (`auto_pend`) use it in place of `TUN_RELAYS_ON`. Without either flag both are 0, as before. `tools/build-uhsdr.sh firmware-pmr171-tunerrelays`: both flags, then the layout, legacy, EEPROM, NOR and full pin checks (not the saicheck).
- `9a0d8d1c` the row finds `tuning` and `pend_start` as `NAME.lto_priv.N`: the base `firmware-pmr171` ELF lists them so (link-time optimizer); `rly` keeps its name. A name listed more than once is refused.
- `5a29d5ab` `docs/device-runs.md`: the row in the rows table and "Plan: the tuner relays on our image", marked as needing the owner there.

## Expected values and where each comes from
- exp 5 `0x4400`: `expander_startup` row 5 (`firmware/expander/expander.c`); the start-up sequence (`tuner_startup_seq`, `relay_startup`) ends with bits 14 and 10 high (group 2's pulse raises 10) and clears bits 9 and 13, already low. The glue's `latch()` puts the strobe back to rest after each pulse.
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

## Fix round (aramder's review, 16 Dec 2026; brief `docs/briefs/fix-relay-image.md`)
- `52c3f0f8` every key-up refused in the relay image: `pmr171_txpolicy_glue.h` sets `PMR171_TX_REFUSE_ALL` under `PMR171_RX_ONLY` or `PMR171_TUNER_NO_TUNE`; `Pmr171TxPolicy_CheckTx` (so `KeyUp`, `Check`, `FreqOk`) and `DmrPtt` then give `TXP_REFUSED_RX_ONLY`, reason "tuner relay test image". `RX_ONLY` itself could not be used: it compiles out the relay driver (`pmr171_tuner_glue.c` line 61). Every key-up path checks there per the code's comment at `CheckTx`; callers checked: `RadioManagement_SwitchTxRx` (`KeyUp`), the BT glue, DMR PTT.
- Host test `build/test_txp_glue_relays` (`test_txp_glue.c` built with `-DPMR171_TUNER_NO_TUNE`): USB, CW, FM key-ups, `Check`, `FreqOk`, `DmrPtt` refused, 6 refusals counted. Passes on `52c3f0f8`; against the base glue it fails to build (2 error lines). The normal `test_txp_glue` passes.
- `ee22f959` plan: every key-up refused; the SWD row reads the firmware's record, not the relays, so clicks or a continuity check are the proof; tuner off pulses all 20 relays (`rly_forget` clears `known`, `rly_todo` moves every unknown relay). Kept as is: a behaviour change was not asked for.
- `053cc173` merges `origin/master`: 74 commits, 0 conflicts.
- Not done in budget: `tools/build-uhsdr.sh firmware-pmr171-tunerrelays` started 06:35:56 UTC, pid 2009882 (`build/fix-relay-image-build.log`), still running (lock wait or build: not known) at 06:43 UTC; the full host suite not run. Not checked: that the new ELF lists `Pmr171TxPolicy_RxOnlyRefuse`.

## Next (fix round, done)
- Build done 06:47 UTC on `053cc173`, its log's last lines: writer: ITCM 22712 B of 65536, DTCM 9788 B of 126976 (stack 117188 B), blob at 0x08100000 layout ok: 5 sections in 0x08020000-0x0813ffff, reset 0x080202f9, store 0x08140000-0x0817ffff, guard 0x08140000-0x081bffff legacy check ok: none of the 163 listed old UHSDR symbols is linked eeprom ok: guard ta; `Pmr171TxPolicy_RxOnlyRefuse` in the ELF: 1. Next: the full host suite under the build lock.
- The owner at the radio: `docs/device-runs.md`, "Plan: the tuner relays on our image" (no key-up; listen for clicks).

## Update to master (update-26, 17 Dec 2026)
- `38d7b87a` merges `origin/master` (258 commits): one conflict, `tools/swd/test_run.py`, both sides added tests at the same place (this branch's `tuner-relays` row tests, master's `tx-row` tests); both kept, nothing else changed. The tuner glue merged on its own: master's stock search (#38), bypass kept (`TUN_RES_BYPASS_OK`) and "never key with relays still to move" (#68) stay, with `TUN_TUNE_ON` still gating the long TUNE, CAT's TUNE and the auto tune.
- Row 2's expected bytes checked against master: `firmware/expander` unchanged since the last merge; master's `tuner.c` changes add the search only, not the relay planner, the start-up positions or the layout. exp 5 `0x4400`, exp 6 `0x5ab4`, start `0x0000b` stand; bypass is now `0x0000b` (#124), not `0xffff4`: the row's `TRLY_BYPASS`, its tests and these docs follow it.
- Master's new fork code (radio_management.c, txcarrier, txprotect, modekey) adds no key-up path around `Pmr171TxPolicy_CheckTx`.
- Tests on `38d7b87a`: `test_txp_glue` all passed; `test_txp_glue_relays` all passed (6 refusals); `test_tuner` 934 checks, 0 failed; `tools/swd/test_run.py -k "tuner_relays or tx_row or symbol"` 53 passed.
- Not run: `tools/build-uhsdr.sh firmware-pmr171-tunerrelays`. A merge check held its lock at 11:05 UTC, and a build left waiting on it breaks the job rules; the build is owed. Full host suite: the merge-check queue.

## Must check (fix-26-2, 18 Dec 2026)
- aramder (review of #26 and #113): the row reads only our record, so relays in the opposite state pass; the check belongs in the steps as a must. `5cc37e24` adds step 7 to Tuner plan row 2 in `docs/device-runs.md`, and the row is a fail unless it passes. `77320853`: the row's description and its pass line say the record is ours and the must check decides the row.
- The check: the radio's SWR, and the owner's meter's watts and SWR, at the lowest power step on one ham-band frequency, through the owner's antenna and external ATU: the stock just after power-on (it comes up bypassed, `docs/stock-firmware.md` tuner (3), inferred there) as the reference, then our relay driver's bypass after start-up and after the tuner on then off. Why the radio's own SWR: the stock's search reads it after each relay move, so its bridge sees the relays; a meter at the jack sees the external ATU, not them, so its watts count more than its SWR.
- This image refuses every key-up, and every image pulses all 20 relays at start-up, so the reading runs on the normal image with #113's relay driver, once aramder's points 1-3 there are fixed; until then row 2 stays open. Each key-up: the owner there and their OK.
- Defaults I chose: the pass margins, SWR within 0.2 of the stock's, watts and the meter's SWR within 10 %. Not measured: how far the opposite state moves the SWR is not known.
- Second choice: continuity across a relay's contacts, radio off (the relays latch). It needs the radio opened and an ohmmeter, and the contacts to probe are not in our notes: a trace first.
- Tests on `5cc37e24`: `tools/swd/test_run.py -k tuner_relays` 9 passed. No build, no radio.

## Next
- `tools/build-uhsdr.sh firmware-pmr171-tunerrelays` on `38d7b87a` once no merge check runs; then the queue's merge check; then row 2 with the owner there.
- Row 2's step 7 waits on #113's relay driver fixed (aramder's points 1-3) and an image built from it.

## Fix round 3 (fix-26-3, 18 Dec 2026; aramder's review of #26 at 6e88c9cb)
- `435f613e` merges `origin/relays-on` (#113 at 060d18a3: #104's driver b8ca1c58 and master). One conflict, `pmr171_tuner_glue.c`'s `Pmr171Tuner_Key`: kept #113's `tx_hz()` and this branch's `.allowed = TUN_TUNE_ON` (the image's tune refusal). The glue now differs from #113 only by `TUN_TUNE_ON` (its define, the key, the auto trigger). `tools/build-uhsdr.sh` merged clean; the image's checks are the full image's but the saicheck, as before.
- Point 1 (image lacks #104): done by that merge.
- Point 2 (`e9618249`): `TRLY_EXP6` 0x5AB4 to 0x5ABF, each from #113's code: the tuner off and `last_on` 0xFF (`pmr171_tuner_glue.c:168`) make a recall due at the first tick, which calls `rly_forget()` and bypass (`:416`); `tun_rly_step` pulses the lowest pending relay first (`tuner.c:844`); `seq_pulse` (`expander.c:133`) leaves the pulsed code in exp 6 and the release writes none back (`tuner.c:852`, `TUN_RLY_NO_CODE`). Relay codes from `rly_base` (`tuner.c:762`), group 1 inverted (`tun_rly_code`). Exp 5 stays `0x4400` (`seq_end` raises bits 14 and 10; `test_expander.c:235`). At `on` the want is computed from the stored match (`trly_exp6`); at start and off it is 0x5ABF.
- Point 2, step 2 (`docs/device-runs.md`): now says all 20 relays click just after start-up, the first tick's forget, and on any band change with the tuner off.
- Tests: `trly_rig` defaults to 0x5ABF; new cases fail 0x5AB4 at start and at off, and pass `on` with a stored match (exp 6 0x532F). Before the fix the 0x5AB4 cases are what the old check passed.
- Step 7's must check (5cc37e24) unchanged.
- Found, not changed (not in the review): step 5 on a band with a stored match switches the tuner on (`TUN_KEY_RECALL`), so its `--label off` would then fail "the tuner is on"; and the row does not read `rly.failed` (the struct is now 36 bytes; the row reads the first 6 words).
- `test_run.py -k tuner_relays`: 12 passed on 63b621c0 (code as `e9618249`).
- Not done: the image's build. A merge check started about 06:08 UTC (ps showed 3.5 minutes elapsed) and was still running at 06:12 UTC, so `tools/build-uhsdr.sh firmware-pmr171-tunerrelays` was not started.
- Next: once `pgrep -f tools/merge-check.sh` is empty, `tools/build-uhsdr.sh firmware-pmr171-tunerrelays` on this branch; then the queue's merge check; then row 2 with the owner there.

## Fix round 4 (fix-26-4, 18 Dec 2026; the two gaps fix-26-3 found)
- Gap 1 (`b297b4fd`, `docs/device-runs.md`, a commit of its own): step 5 now says to use a band with no stored match (one where step 3 gave no clicks), and why: on a band with a stored match a long TUNE recalls it and switches the tuner on (`TUN_KEY_RECALL`), so `--label off` would fail "the tuner is on" and the row would stop testing bypass with the tuner off. Chosen over changing the check to `--label on` for that reason. Nothing in our notes forgets a stored match without writing settings, so "forget the match first" is not offered; if every band has a match the step is skipped and the record says so. `--label off` stays, and the row's code needed no change for this.
- Gap 2 (`8deafefb`, `tools/swd/run.py`, `tools/swd/test_run.py`): the row reads 9 words of `rly` (`tun_rly_t` is 36 bytes: `tries` is byte 32 and `rly.failed` byte 33, in word 8, from the struct's layout in `firmware/tuner/tuner.h`; the layout was worked out by hand, not checked with the compiler) and fails when `rly.failed` is not 0 ("fell back to bypass" for 1, "stopped for good" for 2), at every label. The size check now wants 36 bytes of `rly` (an ELF with the old 24-byte size is refused). The doc's row table and stop list name `rly.failed`.
- Tests: new cases for `rly.failed` 1 at start, 2 at on, 2 at off, and a refusal of a 24-byte `rly`; the rig's `rly` is 9 words. NOT RUN: a merge check (pid 1831346, started about 06:08 UTC) was still running after 17 minutes, and the brief forbids the test run beside it. So the fail-before-pass-after is owed.
- Build of `firmware-pmr171-tunerrelays`: NOT RUN, same wait (the check holds the build lock).
- Next: when `pgrep -f tools/merge-check.sh` is empty: `python3 -m pytest tools/swd/test_run.py -k tuner_relays` (expect the new cases to pass; to show the fail, run the new tests against the previous `tools/swd/run.py` from `545dbea4`), then `tools/build-uhsdr.sh firmware-pmr171-tunerrelays`, then the merge check.

## Fix round 5 (fix-26-5, 18 Dec 2026; the whole-diff review's M3, L4, L5)
- M3 (`b2140acf`): the relay coils are a row keyed by model and variant. `tun_layout_t.rly` points to `tun_rlymap_t` (relay count, each relay's group and base code, the groups whose +1 code sets position 0, the start-up positions); the PMR-171 row (`rly_pmr171`, `tuner.c`) holds the old constants. `TUN_RLY_N`, `TUN_RLY_START`, `rly_base` and the 4/12 split are gone; `tun_rly_t` carries its row (`map`, after the 9 words `run.py` reads, so the struct is 40 bytes); `tun_key_wait_ms` counts the row's relays. The pulse's bus steps come from `expander_relay_wiring(model, variant)` (`expander.c`: each group's code shift, strobe, select, and the two shape flags); the glue's `grp[]` is gone and `latch()` takes group 0 from that row. No row: no relay pulsed, `latch()` writes nothing, and with no layout the tuner is absent (tunes refused).
- Same bits on the PMR-171: test_tuner's new `test_rly_rows` checks every relay's group and both codes against the old constants and the whole pulse sequence (unknown to 0x5A5A5) code for code; the old tests run unchanged against the row (the old constants defined in the test). test_expander's stock-step comparison of each group's pulse passes on the row, plus a no-row refusal. One test setup changed: the zeroed planner at test_tuner.c:1076 now names its row (`R.map = PM`).
- L4 (`157b1353`): panelsim scene `rlytx`: tuner on and settled, a normal TX (not the tune's carrier), short TUNE in TX: no relay pulse in 100 ticks of TX; after the unkey the tuner is off and its relays move. RECALL and clear asked in TX are not in the scene. The scene passed at once: it was not shown to fail with the rule undone.
- L5 (`b2140acf`): the glue's comment on the hold no longer warns of the removed latch-back; it says what `latch()` is left for.
- Checks on `b2140acf`: `firmware-pmr171` and `firmware-pmr171-tunerrelays` built through `tools/build-uhsdr.sh`, both exit 0, layout ok; test_tuner 1062 checks, 0 failed; test_expander all pass. On `157b1353`: panelsim 136/136 scenes pass, `rlytx` ok. Not run: the other host tests that link `expander.c` (the merge check runs them).
- Left as found: the start-up sequence (`tuner_startup_seq`, `expander.c`) is still the PMR-171's alone and uses its row directly; `run.py`'s comment "36 bytes" for `tun_rly_t` is now out of date (it reads the first 36 of 40, which hold). M1 and M2 untouched (the owner's).
- Next: aramder's re-review of #26.
