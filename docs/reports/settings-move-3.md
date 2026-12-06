# settings-move-3

Branch `settings-move-3` in both repositories. Fork: 30398cf3, e67dded4, 9231cba7. Here: 3559c62f, b5c066e1, 23bdbd08; docs a16e8831.

- Review 2 and 3 (VOX): in TX or with a PTT asked for, only arming is refused (VOX off to on, VOX level 0 to more with VOX on); off and down go through, on the page and over the link (7 only for a busy refusal). Fork 30398cf3. Test: panelsim `set` VOX table (sim_main.c).
- Review 4: line in gain also sets `ts.tx_gain[source]` for every source but the mic (line in right, USB audio, USB I/Q), as UHSDR's case did; help says so. Test: panelsim `set`, each source.
- Review 5: panelsim counts `Codec_SwitchMicTxRxMode` and the glue's `UiDriver_RefreshEncoderDisplay` (renamed for the glue only, mainbuild.py) and checks line in right.
- Review 7: mode panel refuses with `ts.ptt_req` too. Review 8: CAT mic gain clamped to 2-99. No host harness builds `pmr171_menu_glue.c` or `pmr171_cat_glue.c`, so these two have no test.
- Not shown: any of these tests failing before its fix. Panelsim never finished a run on the final code: runs 1-4 hit build errors in my own sim edits (each fixed), and run 5 (23bdbd08) was still going at the budget's end and was stopped. So the new `set` checks have not run at all.
- Receive part 1 (fork 30398cf3, here 3559c62f): AGC (375), AGC threshold (376), NB level (76), NB time (565), NR strength (161), NR type (563), LMS gain (564), notch width (648). Setters keep UHSDR's side effects (AGC switch_mode and AgcWdsp_Set, NR alpha only with NR on, notch chain rebuild). Menu entries removed for all 8. Handler cases removed for AGC mode, AGC threshold, NR strength, NB setting, LMS gain/NB time. NR type and notch width keep their cases, because the mode panel drives them. V1 aliases added to web/settings.js; test_settings pins and §1 rows added.
- Bank 1: 67,868 B free after part 1 (firmware-pmr171 build of that tree, warnings 37). Not measured after e67dded4 or 9231cba7 (tx_ids changes only).
- Review 9 (docs) a16e8831. Review 10: removed the empty ifdef. tx_ids loses the review's five dead ids only (9231cba7). e67dded4 had also dropped the TX lock, range, region and SWR ids, which test_menuwalk pins; 9231cba7 put them back.
- The V1 aliases now have a node test (b5c066e1).
- Checks on 23bdbd08 / fork 9231cba7: test_settings 32666 checks, 0 failed; test_uiapps 14712, 0 failed; node 252/252. test_menuwalk: 8 fails, all `test_noise_items` (noise-tools-4). That test pins NR type, notch width, LMS gain and NB time as MENU_BASE items, and the LMS/NB-time case. The brief removes those items, so the test is out of date: for the coordinator. Builds rx, both and the final pmr171: not run (stopped with run 5).
- Left: Receive part 2 (SSB/CW edges 656-659, band pull, keep out-of-band frequency, RX filter model); the other two reviews' minor findings; fail-before runs.
- Next: run panelsim on 23bdbd08 and fix whatever `set` reports. Then run the builds firmware-pmr171, -rx and both, with layout checks. Settle test_menuwalk's noise pins. Then do Receive part 2, and after that groups 5 onward.
