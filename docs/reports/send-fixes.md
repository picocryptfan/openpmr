# send-fixes: stops from any link, TX settings at once, audio after a key, include order

Job of 30 Nov 2026 (brief `docs/briefs/send-fixes.md`), from `hold-review.md` findings 2 to 5. Base here `a9342d1`, fork `31519d48`. Commits: see each item; hashes are in the branch log (`send-fixes` in both repositories).

## Items

1. **Stop from any link.** `oproto_needs_control` (`firmware/oproto/oproto.c`): FT8_SEND action 0 and TEXT_SEND with the clear flag and no text need no control, as PTT off. `docs/protocol.md` §2.3 and the two table rows say so. Tests: `test_oproto` "a listen-only link's FT8 Stop reached the app", "FT8_SEND action 1-3 while listen-only: 4", the TEXT_SEND pair. The glue's Stop (`Pmr171Ft8_Send`, action 0) stops whatever send runs, whoever started it. A listen-only link's Stop also sets that port's `ft8_on` (FT8 pushes to it, read-only data). TEXT_SEND has no handler in the fork yet, so its change only shows once the text queue is wired.
2. **TX settings act at once.** `Pmr171TxPolicy_Tick` (fork `pmr171_txpolicy_glue.c`), called each main-loop pass after the PTT handler (`ui_driver.c`), compares TX lock, the TX range and the region with the last pass (`txp_settings_same`, new in `firmware/txpolicy`, no rule or order changed). On a change it calls `RadioManagement_Pmr171TxRecheck` (`radio_management.c`): while keyed, `Pmr171TxPolicy_Check(df.tune_new, mode)`, and on a refusal the frequency move's unkey (drop CAT PTT, the link's TX refused, tune off or `SwitchTxRx` to RX or `tx_stop_req`). An allowed change leaves TX on. It catches every writer: the menu (`ui_menu.c` TX lock, TX range, region), CAT's region (`pmr171_cat_glue.c:586`), a link's SET_VALUE (refused while keyed anyway, ERROR 7). An FT8 send then stops with 3 (TX ended). Tests: `test_txpolicy` `t_settings_same`; `test_txp_glue` the tick (a recheck on each change, none without).
3. **USB audio after a panel-key stop.** `fx_run_in.other_tx` (a source that holds TX: CAT, the link's PTT, VOX, tune); `fx_run_audio_free` frees on it, not on `other`. Any panel key still stops a send (`other`). Glue: `other_holds()`. Tests: `test_fxrun` "panel key: silence while TX is still on", "panel key: freed once TX is off", "other: another source's TX gets its audio at once".
4. **Include order.** `uhsdr_types.h` stops a PMR-171 file with `#error` when `bool` is already defined as it is first included. `tools/build-uhsdr.sh` `boolorder`, run with `firmware-pmr171`, checks a file with `<stdbool.h>` first fails with that message. The FT8 glue keeps its order.

## Checks

Pending: host tests, hamlib, pytest, web tests, the three images.

## Next

Run the checks on the final commits, then fill in Checks and the warnings.
