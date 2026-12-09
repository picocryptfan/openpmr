# tx-vu-3: tx-review-7's must-fix and should-fixes; TX between ham bands

9 Dec 2026. Branch `tx-vu-3` in both repositories (main from 8baf099d, fork from a6daab40).

1. **No VFO swap or split change while keyed.** Main: `cat_dispatch.c` 0x1B and 0x1C ignored in TX, echo kept. Fork: `UiAction_ToggleVfoAB` and `UiDriver_SetSplitMode` return in TX (`ui_driver.c`), so every route (CAT 0x1B/0x1C glue, the panel's A/B key `P171_UA_SWAP`, the link's OP_KEY through `apply()`, UHSDR's F4 and FT-817 driver) stops there; the CAT glue's `glue_select_vfo`/`glue_set_split` return in TX too. `t_cat_vfo_keyed` (`test_cat.c`): the review's two inputs (28.5 MHz AM/NFM, 14.2 MHz USB/CW, A = B, keyed, 0x1B 01 and 0x1C 01): 3 checks fail with the dispatcher fix out.

Next: item 2 (coupling factor at start-up).
