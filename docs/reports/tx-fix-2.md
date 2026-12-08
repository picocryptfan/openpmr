# tx-fix-2: tx-review-3's findings 2, 3, 5, 6 and 7

8 Dec 2026. Main `tx-fix-2` cd558599 (code), 23f0062c (panelsim stubs); fork `tx-fix-2` 31429e58, on integ-13 (main c453e580, fork 0922fb0d). TX lock and TX range defaults untouched; `PMR171_DAC_HF` and `PMR171_VU_CONFIRM` still 0; eepromcal's band index only called. Both repositories were committed once for all five items, not one commit per item.

## Findings
- **2 (band index)**: `txsw_move_refused` (`firmware/txswitch/txswitch.c:275`) also refuses when the key-up's index and the new one differ; `Pmr171TxSwitch_MoveRefused` (`pmr171_txswitch_glue.c:84`) passes `Pmr171EepromCal_BandIndex` of both. Test `test_txswitch.c:227`: index 3 to 5 unkeys, inside 3 stays keyed. Failed (2 FAIL) with the index check taken out.
- **3 (failed steps)**: `Pmr171TxSwitch_Other` returns 1 on `expander_key_set != EXP_OK` or a DAC write error (`glue.c:144`); `Pmr171TxSwitch_Run` (`glue.h:46`) returns the first failed index, stops on the key path, and adds the unkey's and step 10's failures to `pmr171_txsw_unkey_fails` (SWD symbol, held at 65535). `txsw_key_failed` (`txswitch.c:285`) says refuse (before a TX pin went high) or unkey (after). `radio_management.c:1363`: either way the unkey's steps run, PTT and CAT PTT drop, reason `TXR_SWITCH_FAILED` (wire 54, "TX off: TX switching failed", on screen; `txrefuse.c:49`, web `oproto.js`, `protocol.md`), and the rest runs as the switch to receive. Tests `test_txswitch.c:232` (refuse, unkey, count) and `test_txrefuse` (54). Failed (2 FAIL) with `txsw_key_failed` always "done".
- **5 (PA9 source)**: `RadioManagement_Request_TxOnLine` (`radio_management.c:1788`) marks a line key-up; used by the mic PTT line and the paddle (`uhsdr_main.c:101,119`) and the PTT pin (`pmr171_pttpin_glue.c:90`). Every other request clears it; tune never passes it. `txsw_source` (`txswitch.c:280`). Test `test_txswitch.c:243`: CAT with PTT held is PB1 alone. Failed (2 FAIL) with the line bit taken from the dah line as before.
- **6 (cap)**: `_Static_assert` at `txswitch.c:53` now at most 250. `txsw_drive`/`txsw_drive_step` kept: host tests call them. A compile-time check, no host test.
- **7 (watts)**: `oproto_x10` (`firmware/oproto/oproto.c:1596`; NaN and negatives 0, held at 65535) for `fwd_dw` and `rev_dw` (`pmr171_oproto_glue.c:1311`). Test `test_oproto.c:137`; failed with the NaN/negative check taken out.

Defaults chosen: the tuner's source-code step is not a failure (0 means the tuner holds its relays off, as before); the reason is shown after the pin too; Codec_PrepareTx's mute is left until the next key-up.

## Checks
- Builds on main 7383a6ee (one commit before 23f0062c, which changes only panelsim stubs) and fork 31429e58: `firmware-pmr171` rc 0, 36 warnings, layout ok, pins ok, bank 1 89,808 B free (floor 65,536); `firmware-pmr171-rx` rc 0, 36 warnings, layout ok, pins ok, 155,216 B free. ELF `/home/user/Work/pmr171-open-source/build/flash/tx-fix-2-31429e58.elf` (9,354,952 B).
- `node --test web/test/` (on 7383a6ee): 265/265. Panelsim (23f0062c): 111/111, rc 0. It failed first on the base too: its stubs lacked `pmr171_watt_on` and `pmr171_watt_w` (power-limit) and my counter; 23f0062c adds them. `make check test FLASH_SRC=/nonexistent` (23f0062c): rc 0, no FAIL lines.

Next: review these changes, then merge both branches.
