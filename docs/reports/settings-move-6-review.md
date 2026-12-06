# settings-move-6-review

Reviewed main `ddf2ac66..6c14feba` and fork `74a4c5e4..ca4e1b2f` by reading the diffs, on 06 Dec 2026 at 13:19 UTC. No build and no runs. Item 1's throwaway result is taken from the job's report, not re-run.

Checked and sound:
- TX flag: deviation, TX tone and tone burst carry `ST_F_TX` (settings.c:145,147,150). The page and the link both reach `row_set`'s guard (pmr171_uiapps_glue.c:338, TX on or `ts.ptt_req`). The link gets there through `Pmr171UiApps_RowSetLink` (:519) and also through `mw_can_change`. The RX tone, squelch and decoder rows have no TX flag, which is right: they don't change what is sent.
- Tone tables match UHSDR: `fm_subaudible_tone_table` has 57 values (0, 67.0 to 254.1, then a trailing 0), and `o_tones` lists the same 57 in the same order. The burst names 1750 Hz and 2135 Hz match `fm_tone_burst_freq` (audio_management.c:340), with a range of 0-2 (`FM_TONE_BURST_MAX`). The brief asks about DCS, but UHSDR has no DCS table in this path.
- The kept cases (ui_menu.c:909-972, `mode_items` at pmr171_menu_glue.c:80) agree with the new setters: both use 0..`NUM_SUBAUDIBLE_TONES` (56) in steps of 1, make the same `AudioManagement_CalcSubaudible*Freq` calls and use the same `RadioManagement_FmDevSet5khz`. `tx_ids` keeps GEN and DEV for the panel. The removed cases (decoder, burst, `CONFIG_PMR171_FM_SQL`) have no other caller: grep finds only their enum entries.
- Store ids 404/304/302/307/303 match ui_configuration.h:515-520,588. Their ranges match ui_configuration.c:276-279,303, and test_fork pins them. The deviation row is keyless (`ST_KEY_NONE + 4` is unique) and is saved through `flags2`. The side effects match the removed cases: the decoder redraws the display in CW and turns the red LED off; the squelch only stores; the burst sets `tone_burst_active` to 0 and loads the mode. The V1 aliases map the six old labels to the same raw values.
- test_settings:47 pins the number of choices to the range, so a missing tone name fails. Each of the scene's new counts fails if its call is dropped.
- Room: master's code at 422187d9 is the same as this branch's base (`ddf2ac66..master` changes only docs). The fork's `pmr171` at 32e7baab has the same tree as 74a4c5e4. `git merge-tree` is clean in both repositories. So bank 1 stays at 70,328 B free and sectors 8-9 at 42,099 B.

Findings:
1. tools/panelsim/main/sim_main.c:301: no check covers the burst setter's `ads.fm_conf.tone_burst_active = 0` (pmr171_uiapps_glue.c:417), so removing that line still passes. The risk is small: the row is refused while transmitting, and a burst only runs then. Minor. Fix: set `tone_burst_active` to 1 before the write and check that it is 0 after.
2. tools/panelsim/main/stubs.c:144-145: the CTCSS stubs throw away the frequency. A setter that loads the wrong tone (a wrong index, or the other select) still passes. Minor. Fix: keep the last frequency and check that it equals `fm_subaudible_tone_table[v]` in the scene.
3. firmware/settings/settings.c:32: the 57th choice, "0.0 Hz", comes from UHSDR's trailing 0 entry. It acts as off for TX (tx_processor.c:583, which needs freq > 0) and for RX (audio_driver.c:1499, freq != 0), but it reads as a tone. Minor. Fix: rename it, for example "none (0.0 Hz)". The name can't be "off": test_settings:50 needs every choice to be different.
4. The local merges, master 422187d9 and fork `pmr171` 32e7baab, are not pushed. `origin/master` is at 6480f947 and `origin/pmr171` at 4e68929e. This is for the coordinator, not a code finding.

The job's report notes that the deviation row can be changed while `ts.iq_freq_mode` is 0, where UHSDR showed OFF (ui_menu.c:974). This is harmless, because the flag only acts in FM.

Verdict: merge. Findings 1-3 are test and wording follow-ups for the next part. None of them changes what is sent.
