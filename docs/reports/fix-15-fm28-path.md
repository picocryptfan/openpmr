# fix-15-fm28-path: FM on 10 m follows the step (issue #15), 22 Dec 2026

Branch `fix-15-fm28-path` off master 9dbee000e. No radio, no key-up. Source: the fm28-analysis review (Aram's 28.5 MHz FM readings of 20 Dec: about 14.5 W at steps 1 and 5 on the direct path).

## What changed (code commit 50ea27c40)
- `txsw_row_t` gains `fm_hi_hz`: FM at 2.5 kHz keys the BK4819 direct (no IF) from this frequency up; 0 means the stock's 28 MHz (`TXC_FM_HI_HZ`). The PMR-171 row sets 30 MHz, so all of 10 m takes the IF path; 6 m stays direct. No other model has a row, so every other model keeps 28 MHz.
- `txc_in_t` gains `fm_hi_hz`; `txc_fm_hi` uses it (0: 28 MHz). The txcarrier glue fills it from `txsw_row(v.b, TXSW_ANY_VARIANT)`, the same model id it uses for `txc_iq_path`. The txswitch glue finds its row by `pmr171_rfpath_model` instead; whether the two ever differ was not checked.
- On the IF path, FM at 28.5 and 29.6 MHz keys the same sequence as FM at 5 kHz: 0x36 is the IF path's value, never the direct floor (0xFF90), and the power loop stays off. The step in effect then sets the drive, as on every other band, and so does every hold that lowers it (#299's derate, the duty cap).
- Hop (choice not in the brief): `hop.c`'s FM edge for model 6 is now 30 MHz, so a hop's path check matches the key-up. That is a second record of the edge, keyed by model only; hop doesn't link txswitch.
- The tuner glue's FM-hi refusal goes through `txc_fill`, so it follows the row by itself; only its comment changed.

## Tests (all on 50ea27c40; host binaries only, no full suite)
- On master the new checks don't build: `txc_in_t` and `txsw_row_t` have no `fm_hi_hz` (3 errors in test_txcarrier, 4 in test_txc_glue, 1 in test_txswitch). Logs in the job folder.
- test_txcarrier: FM 2.5 kHz at 28.5 and 29.6 MHz with the 30 MHz edge keys the IF sequence (BK4819 at dial + IF, 0x36 not the marker 0xFF90); 5 kHz unchanged; edge cases 29.999999 / 30.0 / 50.5 MHz, edge 0 (28 MHz), edge 28 MHz. ok.
- test_txc_glue: PMR-171 (A 2, B 6) at 28.5 and 29.6 MHz, steps set/in effect 1/-, 5/-, 25/-, 25/1: not refused, keyed, no direct 0x36 (0xFF90-0xFF97), loop off after 50 readings. A switch that keyed no HF path (TX range, trip, TX lock) writes nothing. 50.5 MHz stays direct; model 3 at 28.5 MHz stays direct. ok.
- Changed tests (the path they covered moved): the fm-10m loop test now keys at 50.5 MHz; the glue's switch stub keys HF under 74 MHz (the PMR-171 row's HF path) instead of 30 MHz; the tune-fm28 test refuses an FM tune at 50.4 MHz and now expects an FM tune at 28.4 MHz to key at the tune level, as USB does; test_hop's 27-29 MHz FM hop is now one path (HOP_OK), with a new check that the cell edge sits at 30 MHz.
- test_txswitch: the PMR-171 row's `fm_hi_hz` is 30 MHz; model 3 has no row. all passed.
- test_txprotect 0 failed, test_hop 78 checks 0 failed, test_tune_glue 0 failed, test_txswitch_fill all passed.
- test_banddrive is not on master (no such test or source), so it was not run.
- The protections: txprotect takes no path input (`txprotect.h` names no FM path), so the SWR trip, PA temperature and watt limit act the same on either path. What the IF path adds is that the step, and every hold that lowers it, now reaches the drive on 10 m FM. These host tests can't show the drive rising from step 1 to 5 to 25: the codec drive by step is UHSDR's audio path, outside these libraries. That needs the radio readings below.
- Firmware build: queued to the coordinator's build queue (`fw fix-chan-mode ...`); its result is not known at this report's commit.

## Radio readings needed (Aram, at his radio, his OK for each key-up)
1. On master, before the fix: 28.500 MHz FM at 5 kHz deviation, steps 1, 5, 10, 15, 20, 25, 12.0 V: watts, 2nd and 3rd harmonics, a 0-60 MHz spur scan, deviation. This is the path FM at 2.5 kHz now takes.
2. On this branch: the same ladder at 2.5 kHz, plus a sub-tone key-up, and 29.600 MHz at step 25. Every step below 10 must read well under 14.5 W, and step 25 under the watt limit.

## Review fixes (review-318, code commit adfd0e3fd, 22 Dec 2026)
1. Item 1, a keyed move across the direct-FM edge: `Pmr171TxCarrier_MoveRefused` and `Pmr171TxCarrier_Move` now refuse a move when FM at the new frequency needs the other path (`txc_fm_hi`, direct or the IF) than at the key-up (kept in `txc_key_fm_hi`). Move writes nothing then, and the caller unkeys fully. `txsw_move_refused` is unchanged: it has no mode input. Test: `test_txc_glue.c`, keyed FM at 29.9 MHz moved to 30.1 MHz, and at 50 MHz moved to 29 MHz. Both failed before the fix (not refused, 2 and 7 events written) and pass now. 29.9 to 29.95 and 50.0 to 50.1 stay keyed.
2. Item 4, one record of the edge: `txsw_fm_hi_hz(model)` in `txswitch.c` (the row's `fm_hi_hz`, else `TXSW_FM_HI_DEFAULT`, 28 MHz). The txcarrier glue and `hop_cell_of` both read it. Hop's own FM edges are gone (its table keeps the 64 MHz IF edge for models 0-7), and test_hop, test_hopsync and test_hoprun now link `$(TXSW)`. A `_Static_assert` in the txcarrier glue holds `TXSW_FM_HI_DEFAULT == TXC_FM_HI_HZ`. Test: `test_txswitch.c`, the helper gives 30 MHz for model 6 and 28 MHz for models 3, 7 and 0xFF. The test didn't build before the fix.
3. Item 3, one lookup: both glues key the row by the switch glue's model, `Pmr171TxSwitch_Model()` (`pmr171_rfpath_model` as it is), not by `v.b`. The txc glue test's model 3 case now expects the helper's 28 MHz where it expected 0.
4. Item 2 and nit 7: test_hop checks same_cell's FM term again: model 7, 27-29 MHz FM is refused (HOP_ERR_FILTER_EDGE), and USB over the same range is kept. The PMR-171's 27-29 MHz FM message now says what the check expects.
5. Nit 5: the edge is now set in `txc_fill` before the variant read, so the IfRefused comment holds again, extended to name the edge.
6. Nit 6: the on-screen text is now "TX off: FM direct path not known" (`txrefuse.c`), with no edge figure. I read "follows the model's edge" as text that names no fixed figure. The comments the review lists as stale (`txcarrier_glue.h`, `tuner.h`, `txrefuse.h`, `radio_management.c`) are unchanged, because the brief allowed no other text changes.
- Tests on adfd0e3fd (host binaries only): test_txcarrier, test_txc_glue, test_txswitch, test_txprotect, test_hop (80 checks), test_hopsync (56), test_hoprun (16), test_tune_glue, test_txswitch_fill, test_txrefuse, test_txrefuse_glue (47) and test_txchain all pass, with 0 failures. `make check-hop` is clean.
- Out of date: `docs/manual/06-protections.md` and `docs/manual/05-transmitting.md` quote the old text "FM >28 MHz not known".
- Found but not changed: in `test_txswitch.c`, the fix-15-fm28 checks of the PMR-171 row come after `if (fails) return 1`, so a failure there prints but doesn't fail the run. The new checks sit before that line.
- Firmware build: queued (`fw fix-chan-mode ...`); its result is not known at this commit.

- fix-318-2 (81b67e56b code, b1782cbe5 manual): the fix-15-fm28 checks now sit before `if (fails) return 1` in test_txswitch (one changed to fail on purpose gave exit 1, then put back); the stale FM-edge comments review-318 lists name `txsw_fm_hi_hz`; the manual quotes "TX off: FM direct path not known" and says FM on 10 m follows the step on the PMR-171 (tested on a computer only). test_txswitch, test_tune, test_tune_glue, test_txrefuse, test_txrefuse_glue (47), test_txc_glue and test_txcarrier pass on b1782cbe5. Still "FM from 28 MHz", not on review-318's list: txcarrier.h (txc_fm_hi_unknown, pa36_fm_hi, bw43_fm_hi), test_txc_glue.c:143, test_txrefuse.c:73, pmr171_txcarrier_glue.c lines 28, 39, 80, 100, 278.

- fix-318-3 (Aram's review at b276658b; code 0b55ec2cc), stopped early: /home fell to 944 MB free.
  - Medium, marked not erased: store id 995 (`EEPROM_PMR171_PWRTAB_MARK`, FIRST_UNUSED 996) holds a one-shot mark,
    0x8000 once run and bit i for band index 9's point i. At the store's load each stored 10 m point is marked once;
    points saved after it are kept. The drive reads a copy with marked points empty (`pwrtab_in_use`), so watts mode on
    10 m falls back to the user's step (not measured, hold_step 0) until a point is saved again; Save point clears
    its mark. The editor's help line says "Measure this point again". Marking keeps the old readings beside a new
    measurement. test_pwrtab's test_remeasure didn't build before (6 errors), passes now.
  - Low 2: TXR 67 `TXR_FM_PATH_MOVE` ("TX off: FM path changes here") noted by radio_management's off_band path when
    `Pmr171TxCarrier_PathMoved`. 65 and 66 copied word for word from pa-derate (#283's and #299's) so the codes line up.
  - Tests on 0b55ec2cc: test_pwrtab, test_txrefuse, test_fmapp and 15 of 16 targets using the changed sources pass;
    test_pttwait doesn't build ("tuner.h: No such file", an include path my change didn't touch; not rerun).
- Radio readings to add (Aram's lows 4 and 5): 3. a watts-mode key-up at 28.5 MHz; 4. a 10 m FM key-up right
  after a 6 m tone key-up (BK4819 0x51 is never written on the IF path); 5. a receive check after a 28-30 MHz FM
  unkey (exp 7 code 3 to 1).

- fix-318-4 (code d5a027800 and 4a4f0dfb1, merge 8e2122c75, docs 03e85cef1 and the next):
  - Merged #320's head 0b0b47a0e (Aram's APPROVED is on that sha). One conflict, 05-transmitting.md's 10 m FM line:
    kept #318's text and added #320's 14.7 W reading and its report link.
  - Low 3: TXR 68 `TXR_FM_IQ_UNKNOWN` ("TX off: FM IF path not known"): `txc_fm_iq_unknown` and
    `Pmr171TxCarrier_FmIqRefused` (FM below the edge refused for TXC_NK_IQ), checked after 58 in the key-up chain.
    It applies only with UHSDR's translation on: untranslated FM needs no I/Q row. test_txc_glue: A 1 and A 3 at
    28.5 MHz refused, A 2 not, 50.1 MHz not; test_txchain 17 checks alone, 133 pairs; test_txrefuse: wire 68.
    Before d5a027800 those tests didn't build (no 68 and no FmIqRefused).
  - Low 7: test_txmove builds again (a `Pmr171TxCarrier_PathMoved` stub, edge 30 MHz): keyed FM 29.99 to 30.000000 MHz
    and 30.0 to 29.999999 MHz unkey with 67 and the dial moves on in RX; one side of the edge stays keyed.
    test_txc_glue: 29.999999 MHz is the IF path, 30.000000 the direct; PathMoved at the edge both ways.
  - Low 6 and the docs: manual 04 (the marked 10 m points), 05, 06 (rows for 67 and 68), 09 and 10; CHANGELOG;
    protocol.md 67 and 68; web/oproto.js TX_CHECKS_MORE 67 and 68 with its test.
  - Tests on d5a027800: test_txmove, test_txchain, test_txrefuse, test_txc_glue, test_txcarrier, test_banddrive
    (the eepromcal glue's), test_pwrtab: all pass, 0 failures. web/test/oproto.test.js: 22 pass, 0 fail, run on 03e85cef1 (web files as at 4a4f0dfb1).
  - A docs script failed part-way and its partial edits were committed (4a4f0dfb1, 03e85cef1) before I saw it;
    the rest followed in the next commit.
  - Not checked: which text Aram saw on A 1 (the review says 54); from the code, the switch's check (45) came first.

## Next
Coordinator: the firmware build (queued after the last commit of fix-318-4), then the merge check. 6 m keeps the
direct path's floor until a 6 m USB ladder shows the IF path follows the step there.
