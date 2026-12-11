# review-fixes: night-review's findings and its three unsettled points

Brief `docs/briefs/review-fixes.md`; review `origin/night-review:docs/reports/night-review.md`. Fork paths under `uhsdr/mchf-eclipse/drivers/`. No device, no build on hardware.

## Items
1. CAT 0x09 while keyed could move TX. `glue_set_freq` wrote `df.tune_new` in TX (`pmr171/pmr171_cat_glue.c:246-248` before); the main loop applies any change (`ui/ui_driver.c:8451-8453`, `UiDriver_FrequencyUpdateLOandDisplay`) through `RadioManagement_ChangeFrequency` in TX (`ui/radio_management.c:959-1012`), which asks the TX policy again (outside the TX range: unkeys) and refuses a relay switch, but otherwise moves TX inside the same filter. Now ignored in TX, echo kept, as 0x0A/0x1B/0x1C: in the dispatcher (`firmware/cat/cat_dispatch.c`, `!in_tx(c)`) and in the glue (returns in TX, neither VFO written). Tests: `test_cat` (`t_cat_vfo_keyed`, `t_dispatch`), `test_catfreq_glue`; each mutant (guard removed) fails. Side effect: a program that retunes while keyed (Doppler tracking in TX) no longer moves TX until unkeyed. Radio row (RX only): CAT PTT is TX, so none; on RX, 0x09 still tunes (catfreq row).

## Next
Item 2 (key bytes on disk).
