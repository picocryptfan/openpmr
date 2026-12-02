# scan-fix report

Branch `scan-fix` in both repositories, from main be09670 and fork 5639d76b. No ARM build, no panelsim, no device calls (per the brief).

## Cause
The scan's signal test compared SET's level (S5) with UHSDR's `sm.s_count`, which counts half S units from S0.5 (the meter's label is (count + 1) / 2, so S5 shows from 9). A count of 5 is about S2.5 (-112 dBm), so any noise floor from about S3 up counted as a signal: each step went to HOLD and, with the default "wait until it drops", sat there for good. The alert drew, the frequency never moved. Confidence high that the units were wrong (the code shows it); fairly high that it's what the owner saw, since an HF noise floor above S3 is normal. A second case of the same kind: in FM with the squelch at 0, `ads.fm_conf.squelched` is always false, so every channel looked busy.

Ruled out from the code: the tick runs on the radio (`ui_driver.c` 10 ms block calls `Pmr171ChanUi_Tick` under `PMR171_CAT && PMR171_BOARD`, both set by `tools/build-uhsdr.sh`); the retune sets `df.tune_new`, which the main loop's STATE_UPDATE_FREQUENCY applies as it does for a CAT set; the step is `df.tuning_step` (kept equal to the ◀ ▶ step by the uikeys glue, 1 kHz if 0); times are ms on both sides (`HAL_GetTick`, `*_ms`); config 491 and 554-560 are clamped by their ConfigEntry min/max and default, and the glue maps a 0 wait or time to 2 s or 5 s.

## Items
1. `chanui_scan_signal(fm, squelched, sql_off, s_count, level)` in `firmware/chanui`, the one call the glue makes: main e9ca9e9 added it with today's behaviour plus its test (test_chanui: 3 failed), fb5580b fixed it (S = (count + 1) / 2, and FM with the squelch off goes by the S level). Fork 602830c0: `scan_tick` calls it with `ts.fm_sql_threshold == 0`. The glue change is not compiled yet (no ARM build allowed).
2. Tests on fb5580b: test_chanui 0 failed, test_scan 0 failures, test_uikeys 7339 checks 0 failed.
3. Not done: the frequency in the scan alert. chanui doesn't hold the frequency (`chanui_scan_state` takes no hz), so it's more than a one-line change.

Defaults chosen: the level matches the meter as shown (S5 stops from the count the meter labels S5); FM with the squelch off uses the S level.

## Device run
1. VFO mode, SSB on an HF band, no signal: hold ▶; the frequency steps up by the tuning step about every 70 ms, wraps at the band top; hold ◀ steps down.
2. Tune near a signal above S5: the scan stops on it and resumes 2 s after it drops (SET wait); try "stay a while" and "stop".
3. FM with the squelch at 0: the scan steps (S level); with the squelch set, it stops on an open squelch. On V/UHF check that `ads.fm_conf.squelched` follows the squelch there (BK4819 path: not checked here).
4. Channel mode: hold ▶ steps used channels.

## Next
ARM build of fork 602830c0 with main fb5580b through `tools/build-uhsdr.sh`, then the device rows above.
