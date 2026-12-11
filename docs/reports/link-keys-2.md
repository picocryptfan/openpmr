# link-keys-2 report (11 Dec 2026, 03:12 UTC)

Result: item 1 not done. The cause of the dropped second turn is not found; no firmware change, so no build was run. Items 2 and 3 done. Branch `link-keys-2` here; the fork's `link-keys-2` has no change (not pushed).

2. Step field: `docs/reports/link-keys.md` row (1) now reads `df.tuning_step` (`df`+8, in Hz), commit 026ea94a.

Findings from the code and radio-check-11's frames (`$CLAUDE_JOB_DIR/tmp/rc11/r2k-raw.jsonl`, `r2bk-raw.jsonl`, `r2b.json`):
- For a turn, KEY_DONE waits only for `lk_turn` + `km_link_steps` to reach 0 (`firmware/oproto/oproto.c:1396-1405`, called at `pmr171_oproto_glue.c:1606`). So seq 7's 147-153 ms means its steps sat untaken about 150 ms: `UiDriver_CheckFrequencyEncoder` (10 ms block, `ui_driver.c:8266`) or `Pmr171Oproto_Poll` (`pmr171_cat_glue.c:1066`) did not run for that long. A turn taken by channel mode or a panel (`pmr171_keys_glue.c:319-320`) would answer within a tick, so that alone doesn't explain the delay.
- Where the steps then went is not known. The link-step drop conditions are TX, `ks.button_just_pressed` and frequency lock (`ui_driver.c:3690`); which one, if any, held is not measured.
- Frames: in all three sessions nothing came in or went out between seq 6's reply and seq 7's KEY_DONE. Sequence each time: STATE_SET (separate session), HELLO, control, STATE_GET, KEY (moves), STATE_GET, about 2 s of SWD reads, STATE_GET, KEY seq 7 (dropped). Later turns at the same 2 s spacing moved their counts, including turns 2 s after a move. So the fault happens once per session (or once after the STATE_SET), not on every turn.
- The settings autosave count went from 3 to 4 during row 2 (`r2.json` rp0 03:04:40, rpE 03:05:08 UTC). A save blocks the main loop for a time that has not been measured (`ui_driver.c:2975-3000`), so it is one candidate for the 150 ms. Whether it fell on seq 7 is not known, and a save does not reset `df.tune_new` (`ui_configuration.c:1576-1610`), so it would not explain the drop.

3. Receive-only rows, not run. (a) Confirm a fix: `rc11.py r2b` (20 m USB, STATE_SET 14 200 000, turns 4 4 1 1 2 4 3). Passes when every turn moves its count and each KEY_DONE comes within 30 ms. (b) Find the cause first, with the same frames: read `pmr171_autosave`, `ks` (`button_just_pressed`), `ts.lcd_blanking_flag` and the key line's `st.panel` just before and just after seq 7's KEY_DONE. Run it once with and once without the STATE_SET first, and once with a 2 s wait in place of the SWD reads.

Next: run row 3(b). Then fix the cause it names, with a host test that replays seq 1-7 and fails without the fix. A cheaper firmware option: add a counter for the longest main-loop pass, read over SWD.
