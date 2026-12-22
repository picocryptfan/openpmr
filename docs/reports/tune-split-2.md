# tune-split-2: #174's tuner glue test on #104

Branch `tune-split-2`, from `tuner-relay-safe` at b8ca1c58 (#104). 19 Dec 2026. No radio.

## Done
1. **The test, ported** (44c2ae3c). `firmware/test/test_tuner_glue.c`, the stubs in `firmware/test/tunerglue_stub/` and the `firmware/Makefile` lines from #174 (78fb18f1), rewritten for #104's glue: its 24-slot tuner memory (the match record is read back through `tun_mem_decode`, and seeded in the old 12-band form, which the load carries over), `Pmr171UiKeys_XitHz`, `Pmr171TxCarrier_CwOffset`, `expander_relay_pulse` and `Pmr171Expander_WaitMs`. `reset()` now clears the glue's own state as well, so the order of the scenarios no longer matters. #174's glue change is not taken: #104's `tx_hz()` already does it.
   - Covered: split, XIT in receive, the CW offset, and all three at once, at the tick's TX check (`tun_start`); the key-up on the TX VFO plus XIT; the tune's band and the saved match (20 m in split, 40 m's match kept); the TUNE key's recall (long TUNE recalls 20 m's match in split); the RX recall (tuner on, and split off again); the auto trigger in split; no split, no XIT, no CW.
   - With `tx_hz()` replaced by `return df.tune_new;` (the RX dial; a copy built by hand, not committed): 60 checks, 22 failed, 19 of them in the scenarios above and the 3 for finding 1.
2. **Finding 1 is still in #104, fixed** (bd93d2ed; the reach added after Aram's #175 review, f64eaea4). In the tuning branch of `Pmr171Tuner_Tick`, `.stop_key` gains `|| tun_band(hz) != tn.band`, with `hz = tx_hz()`. A split change, a VFO swap or a dial move to another band, in the RX ticks before the key-up or while keyed, stops the tune. Since the #175 review it also stops when `hz` is further from `tn.hz` than `tun_reach_hz(&tn, tn.hz)`: the match is stored at `tn.hz`, so a 50 kHz move at 7.1 MHz (reach 35.5 kHz) stored the new frequency's match under the old one. A 10 kHz move still lets the tune go on; tests check both. Before the fix, at 44c2ae3c: 60 checks, 3 failed ("split off before the key-up" twice, "dial to another band before the key-up"); after: 0 failed.
3. **Finding 2 (XIT left out of the tune's check) is already covered by #104.** `tx_hz()` (pmr171_tuner_glue.c:182-186) adds XIT in receive, and `check()` gets that value through `tun_start(&tn, hz)`. The test's XIT cases check it.
4. **Finding 3 is still in #104, not fixed.** The DOT carrier's own TX check in `carrier()` (pmr171_uikeys_glue.c:822) uses `txp_tx_hz(df.tune_new, uk_rx_xit_hz(&st.rx))`, the RX dial in split. The change is one line, `RadioManagement_GetTXDialFrequency()` in place of `df.tune_new` (in RX it returns the TX VFO's dial in split, the dial otherwise). No host test builds `pmr171_uikeys_glue.c`, so it could not be fixed with a test, as the brief asks. SwitchTxRx's own check still covers the real frequency, so no carrier goes out unchecked. Left as it is (Aram, #175 review): the key-up checks again, so the wrong dial can only give a wrong message or a needless refusal.

## #168's same-band count, once both are in
`origin/autotune-run` (1b485efd) takes `hz = df.tune_new` in the tick (glue :282) and passes it to `tun_auto_want(&tn, hz, rd_fwd, ...)` (:376), and `tun_key` gets `df.tune_new` (:232). Merged with #104, all three take #104's `tx_hz()`:
- the count's band (`auto_band`, tuner.c:693-698) is then the band of tx_hz() keyed, the TX VFO plus XIT plus the CW offset, and `tun_recall`'s reset of `auto_band` (tuner.c:643) gets tx_hz() in RX, the same frequency; so in split both follow the TX VFO, and a change of the TX VFO's band clears the count.
- `tun_auto_want` keeps #168's four-argument form; `tun_auto_restart` stays in RX only.
- `Pmr171Tuner_SimState` (:430) is panelsim only.
- This test's auto scenario then needs one key-up per run (#168's restart). It is not run against #168 here.

## Tests and builds, on f64eaea4
- `test_tuner_glue` 65/65; `test_tuner` 1049/1049. The 50 kHz case fails on bd93d2ed's glue (65 checks, 1 failed). On bd93d2ed: 60/60. No full host suite (the merge-check queue runs it).
- Builds through `tools/build-uhsdr.sh` on f64eaea4 (and on bd93d2ed, the same): `firmware-pmr171` rc=0, 36 warnings, 0 errors; `firmware-pmr171-rx` rc=0, 36 warnings, 0 errors; their layout, EEPROM, legacy and pin checks ok.

## Up to master (tune-split-3, 21 Dec 2026), f1b91e18
- Merged master (a merge commit). `firmware/Makefile` conflicted: the branch's `TUNG_T` clashed with master's (fix-133-3's tune glue test), so the branch's is `TUNGR_T`. The glue merged without a conflict, but its two stops overlapped.
- The coordinator's choice: master's stop as it is (fix-133-13, merged with review in #133): `tuner.c:634` ends a tune on any change of the glue's `.hz` in the gaps between key-ups. The branch's `.stop_key` addition (another band, or past `tun_reach_hz`) is removed, so the glue is master's again and this pull request changes no firmware.
- `test_tuner_glue.c`'s 10 kHz case now expects the tune to stop with nothing saved, with a comment naming fix-133-13; before that edit, on the merge: 65 checks, 1 failed (`:317`, "the tune goes on"). Stubs for master's `RadioManagement_PowerStepSet`, `PMR171_POWER_STEPS`, `Pmr171TxCarrier_FmHiRefused` and `Pmr171TxCarrier_TuneKeyUp` added.
- Not covered now: master's `.hz` is 0 while keyed (`tx ? 0u : hz`), so a band change while keyed no longer stops the tune through the glue as the branch's stop did. No test here checks that case.
- Tests on f1b91e18: `test_tuner_glue` 65 checks, 0 failed; `test_tuner` 1294, 0 failed; `test_tune_glue` 0 failed. No firmware build, no full host suite (the merge-check queue runs it).

## Next
The push dismissed Aram's approval of 2139eda8: his review again. Finding 3 waits for a host test of the uikeys glue, or goes in with the radio check.
