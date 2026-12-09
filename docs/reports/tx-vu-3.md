# tx-vu-3: tx-review-7's must-fix and should-fixes; TX between ham bands

9 Dec 2026. Branch `tx-vu-3` in both repositories (main from 8baf099d, fork from a6daab40).

1. **No VFO swap or split change while keyed.** Main: `cat_dispatch.c` 0x1B and 0x1C ignored in TX, echo kept. Fork: `UiAction_ToggleVfoAB` and `UiDriver_SetSplitMode` return in TX (`ui_driver.c`), so every route (CAT 0x1B/0x1C glue, the panel's A/B key `P171_UA_SWAP`, the link's OP_KEY through `apply()`, UHSDR's F4 and FT-817 driver) stops there; the CAT glue's `glue_select_vfo`/`glue_set_split` return in TX too. `t_cat_vfo_keyed` (`test_cat.c`): the review's two inputs (28.5 MHz AM/NFM, 14.2 MHz USB/CW, A = B, keyed, 0x1B 01 and 0x1C 01): 3 checks fail with the dispatcher fix out.

2. **The store's coupling factor wins at start-up, 50-150 only** (fork f09494fb, main 8d9f93ad). `eepromcal_cpl_take` (`eepromcal.c`): a band is held only when the store's factor is 50-150 (59 refuses the rest), and its factor goes in `calc[]`. `Pmr171EepromCal_LoadTx` keeps them; `Pmr171EepromCal_UseCoupling` copies them into `swrm.coupling_calc` right after `UiDriver_Init` (`uhsdr_main.c`), so UHSDR's saved value no longer wins. `test_cpl_take` (`test_eepromcal.c`): 4 checks fail with the 50-150 check out. The order in `uhsdr_main.c` has no host test (main isn't host-built).

3. **Refusal 59 and the meter pick the coupling band from one frequency** (fork aac8a079, main fb6508b3). `pmr171_meters_glue.c` takes the factor from `eepromcal_cpl_factor(tx_hz)` (`eepromcal.c`: `eepromcal_cpl_band` of the TX dial, the same function and frequency 59 checks, `radio_management.c:1449` `tune_new`), no longer `ts.coupling_band` (set from the LO, :1047-1053); 60 MHz up stays x1. `test_cpl_factor`: every edge of the table, 59.995 MHz gives 6 m's factor, 60 MHz the default. The glue's old `ts.coupling_band` read has no host model, so no host test fails with the glue edit out.

Next: item 4 (sweep between ham bands).
