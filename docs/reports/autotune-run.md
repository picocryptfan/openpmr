# autotune-run: the auto tune trigger acts on a run of readings, not one

Branch `autotune-run`, stacked on `autotune-default` at 4b21b5a8 (#135). Finding S1 of the meter and tuner review: the auto trigger acted on a single meter result.

## Done
- e432f8e2: `tun_auto_want` (firmware/tuner/tuner.c) fires only on the 4th result in a row (`TUN_AUTO_RUN`) that has at least 0.25 W forward (`TUN_MIN_CALC_W`), an SWR above the setting, and the same band. Any other result (low SWR, under the floor, NaN forward, `TUN_SWR_FAILED`, a band change, a tune running, auto off) starts the run again. `tun_auto_restart` sets the run to 0; the glue (`pmr171_tuner_glue.c`) calls it on every tick in RX, so each key-up starts from 0. The glue passes `TUN_SWR_FAILED` when forward or reflected watts are not finite, so a failed reading never counts. A missing reading (no new meter result) is not fed to the trigger at all, as before.
- Unchanged: the setting and its off choice, the 0.25 W floor, once per band, the SWR trip and every other protection. Nothing differs by model.

## The run's length
- The meter makes one result per 5 calls (`METERS_PWR_SAMPLES`, firmware/meters/meters.h:20) of `RadioManagement_UpdatePowerAndVSWR`, which runs in the 10 ms block of the UI loop (ui_driver.c:8332, the 100 Hz sysclock; the call at 8375): a result every 50 ms when the loop keeps time.
- 4 results: a steady high SWR starts a tune after 200 ms of keyed TX (later if the loop runs late). One result among low ones never does.
- Trade-off: on SSB voice the run needs 200 ms of speech above 0.25 W with the SWR over the setting; pauses between syllables restart it. CW the same: a 50 ms result that falls in a gap between elements reads under 0.25 W and restarts the run (at 20 WPM an element gap is 60 ms, a letter gap 180 ms), so the trigger can miss on CW as on SSB voice. The SWR trip stays the protection. Not measured on the radio.
- F1 (review of #168), after #163 merges: in the review's reading of #163, a failed ADC read gives no meter result at all (`meters_feed_pwr_trip` drops it), so the run neither counts nor restarts across it: it pauses, and the next good result continues it. Not checked here (#163 is not on this branch). Bound: keyed with no SWR result for 250 ms (`TXPR_SWR_STALL_MS`, firmware/txprotect/txprotect.h:38), the no-SWR watchdog trips, the radio unkeys and the RX tick restarts the run. Every result counted is still a real high-SWR result on the band. Once #163 is in, "a failed reading starts the run again" (above, and the comment at tuner.h:224-226) holds for `TUN_SWR_FAILED` only, not for a failed ADC read: left as it is, as the brief asked for no other change.

## The trigger's band in split (F3)
- The trigger already counts on the band transmitted on, in split too: no code change. It runs only in TX (pmr171_tuner_glue.c:373). At a key-up `RadioManagement_SwitchTxRx` loads the TX VFO's dial in split (radio_management.c:1421) and sets `df.tune_new` to it (:1663) before the mode becomes TX (:1777); a refused key-up ends in RX. In TX, `RadioManagement_GetTXDialFrequency`, the TX checks' source, returns `df.tune_new` itself (:1203-1206). So no test can fail with the RX dial's band: it is never in `df.tune_new` while keyed. None added.
- Where the review's F3 does hold, outside this change (for the coordinator): in RX the glue's `df.tune_new` (glue.c:282) is the RX VFO's dial in split. A tune that starts after the unkey, auto or TUNE, calls `tun_start` with it (:293): the TX check, the match cleared and the result stored all go to the RX dial's band, while the tune's carrier keys on the TX VFO's frequency (`RadioManagement_Tune` keys through `SwitchTxRx`). The match recalled in RX (:345-349) is also the RX dial's band's, and relays never move in TX. Changing that changes TUNE too.

## Tests
- test_tuner on e432f8e2: 954 checks, 0 failed. New checks: one high result in every 3 over 40 results: no tune; a steady high SWR: a tune on the 4th result, once; a run broken by a low SWR, a result under the floor, a failed reading, NaN forward: starts again; a new key-up (`tun_auto_restart`): starts again; a band change: starts again. The earlier auto checks now feed a run (helper `auto_run`).
- Checked against the change undone, in copies outside the tree: the run test removed (the trigger fires on one result): 11 checks fail, every new one and the three earlier ones that expect a run; `tun_auto_restart` emptied: 1 fails, the key-up check.
- test_tuner on 6f370c99: 957 checks, 0 failed. New (review of #168): a tune started part-way through a run, and auto turned off part-way, each end the run. With the restart at the auto-off and tune-running gate undone (tuner.c:688 keeping the run), both fail (957 checks, 2 failed). Auto off reaches the tuner only in RX on the radio (the glue's `cfg_now`), where the RX tick restarts the run anyway.
- Builds on a852a0fe (code as e432f8e2), through tools/build-uhsdr.sh: firmware-pmr171 exit 0, firmware-pmr171-rx exit 0. No full suite (the merge-check queue runs it).

## Next
- Draft pull request open, base `autotune-default`; the coordinator's merge check and review. Not tried on the radio.
