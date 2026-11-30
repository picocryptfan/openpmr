# settings-fixes: the settings-review's six fixes

Branch `settings-fixes` here and in the fork. Running record; Next at the end.

## 1. Take-back, both ways
- `firmware/keys`: `keys_step_src` takes the panel's and the link's keys apart. While the panel's LEFT is down, and after it until the link lets go of all its keys, the link's keys are left out of the scan; each key's latest press is marked the panel's when the panel's key was down in it, and the mark lasts past the release. The glue's `Pmr171Oproto_Key` asks the mark (`Pmr171Keys_FromPanel`), not `lk_code` at the event's end.
- Tests (`test_keys` `test_source`, new API): link short LEFT stays the link's; panel short LEFT; link holding MODE and re-sending while the panel's LEFT is pressed; link holding LEFT itself.

Commits: here `a8e0496`, fork `de12d795`.

## 2. SWR trip never off (as written; the owner hadn't answered)
- `txprotect`: `TXPR_SWR_OFF` is gone; `TXPR_SWR_MIN` 2. Any threshold outside 2-10 is a bad setting (key-up refused), never off; the SWR watchdog and count run at every threshold. `txpr_swr_step` makes anything outside 2-10 the default 3 at every load (the done flag is still set, unused now).
- Fork: the config entry's lowest is 2 (a stored 1 is out of range, so it loads as 3), and the menu item steps 2-10 on the PMR-171. The panel and the link share that one handler, so the link can't set 1 either.
- Tests (`test_txprotect`): threshold 1 refused; threshold 2 keeps the watchdog and trips at 2.5; 1, 0 and 11 load as 3; 2 stays. Three old tests that asserted "1 is off" changed with the rule (two TOT tests now use the VSWR scan to keep the watchdog out).
- Commits: here `fbceefe`, fork `515402cf`.

## 3. TX items
- Added to `tx_ids`: `CONFIG_FREQUENCY_CALIBRATE`, `CONFIG_PMR171_RFPATH_MODEL`, and from the sweep `MENU_SIDETONE_FREQUENCY` (the CW TX offset is the sidetone, `radio_management.c:593-597, 1409-1421`), `MENU_CW_OFFSET_MODE`, `MENU_CW_AUTO_MODE_SELECT` (the CW sideband), `MENU_FM_DEV_MODE`, `MENU_FM_GEN_SUBAUDIBLE_TONE`, `MENU_FM_TONE_BURST_MODE` (FM TX modulation), `MENU_DIGITAL_MODE_SELECT` (switches the demod mode); `CONFIG_TX_OUT_ENABLE` is not built on the PMR-171 (TX Range replaces it). Keyer speed, weight, paddle reverse and sidetone gain don't change frequency, wiring or path; left out.
- `radio_management.c:1536` is `Request_TxOn` (refuses under `PMR171_RX_ONLY`); `:1576` lets the TX switch run with TX Lock on when the mode is CW or CW text entry is on (`|| ts.dmod_mode == DEMOD_CW || ts.cw_text_entry`). **Warning:** whether TX Lock holds in CW then rests on the TX check inside `SwitchTxRx`; not read here, not changed (txpolicy is out of scope).
- Test (`test_menuwalk` `test_lists`): reads the fork's `pmr171_menu_glue.c` and checks each name is in `tx_ids`, and that a flag-2 item is ERROR 7 during TX. Commit: here `ca680c8`, fork `20b08a12`.

## 4. Actions
- Added to `action_ids`: `CONFIG_RTC_START`, `MENU_DEBUG_CLONEOUT`, `MENU_DEBUG_CLONEIN` (same commits, same test).
- `CatDriver_CloneInStart` (`cat/cat_driver.c:1001`) only sets the CAT state to clone-in. The receive (`:911-980`) reads FT-817 clone blocks into a local buffer and ACKs each; the final processing is a TODO, so clone-in writes nothing to config, flash or the EEPROM. While it runs (until done or its timeout) normal CAT is not served.

## 5. Load cap
- Per port, one main-loop pass handles at most 8 frames (`MW_PASS_FRAMES`); USB's ring and Bluetooth's receive ring are read a byte at a time and left alone at the cap. A frame decoded past the cap is held (one per port) and goes first on the next pass, before any new byte, so its pointers into the decoder's buffer still hold.
- SET_VALUE's steps run over passes: 250 a pass (all sets together), 16 while TX is on or asked for (`MW_PASS_STEPS`, `_TX`; the 1000-step cap per request stays). While one runs, that port's later frames wait. If TX starts part way on a TX item, it ends with ERROR 7 at the value it reached. A closed port cancels it.
- Test (`test_menuwalk` `test_flood`): 40 SET_VALUEs of 300 steps during TX, each pass at most 16 steps and 8 frames, all 40 replied, every step run.
- Commits: here `2e2f515`, fork `95581801`. The glue's drains and hold aren't host-tested.

## Checks
- `make -C firmware check test`: exit 0, no FAIL, on here `2e2f515`; `test_menuwalk` again on `fb2a63b` (only the list test changed). `make hamlib`: 33 passed of 33; `node --test web/test`: passed (both on `2e2f515`; nothing they read changed since).
- Builds on fork `cd4da284`: `firmware-pmr171-rx` rc 0, 37 warnings; `firmware-pmr171-negtest` rc 0, 37 warnings (built at 03:43 UTC, possibly from the earlier commit `95581801`: an earlier runner I meant to stop kept going). **`firmware-pmr171` fails at the link** (rc 2, `collect2: ld returned 1`, 26 warnings before it): . Not fixed: out of calls.

## Device run would confirm
1. The panel's LEFT while a client holds MODE and re-sends the hold: control comes back. 2. A client's own short LEFT: a plain step, control stays. 3. A client holding LEFT itself: UHSDR may report the link's part as a hold first (not host-tested). 4. A SET_VALUE flood during TX: the SWR trip and TOT still act on time.

## Next
- Read the link error in `tools/build-uhsdr.sh firmware-pmr171`'s log (the `ld:` lines above `collect2`), fix it, then the three builds one at a time with the guard wait, and rerun `make -C firmware check test` on the final commits.
