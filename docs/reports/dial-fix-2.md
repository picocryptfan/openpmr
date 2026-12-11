# dial-fix-2

Brief `docs/briefs/dial-fix-2.md`. Branch `dial-fix-2` in both repositories, based on dial-fix (main 4283246a, fork 2474106b).

1. **CAT's frequency set moves the band** (fork db5e1124, main 1e2299d8): `glue_set_freq` (`pmr171_cat_glue.c`) calls `Pmr171UiKeys_TuneBand(f)`, the call STATE_SET makes, and writes the other VFO after the move (new band's). The old `df.tune_new` write stays when the CAT sandbox is on (`FLAGS1_CAT_IN_SANDBOX`, it keeps CAT out of the band memory) or keyed (no band move in TX; CAT's 0x09 is not refused in TX, `firmware/cat/cat_dispatch.c:234`). CAT runs from the main loop's ring (`pmr_frame_poll`). New harness `test_catfreq_glue` (Makefile cuts `glue_set_freq` out): fails with the old write back, with the other VFO written first, and with the keyed test dropped.

Next: item 2 (V/UHF power by frequency, `radio_management.c` `RadioManagement_SetBandPowerFactor`).
