# review-fixes-2: KEY_DONE after a short press acts, the link's three lows, the model answer before the load

Brief `docs/briefs/review-fixes-2.md`. Fork paths under `uhsdr/mchf-eclipse/drivers/`. No device, no flash write, no key-up.

## Items
1. Model answer before the load's clamp: fork 4b60609f. `Pmr171Expander_ApplyAnswer()` moved from after `UiConfiguration_LoadEepromValues` (`ui/ui_driver.c:5859` before) into it, right after `UiConfiguration_ReadConfigEntries` (which reads setting 671, `ui/ui_configuration.c:609`) and before the dial loads that call `Pmr171Tune_Clamp` (`UiConfiguration_LimitFrequency`, `:1032`, called at `:1056` and `:1531`). No host test: `ui_configuration.c` builds only in panelsim (its `sim_ma_applied` stub counts applies; coordinator's run). Radio row (RX only): settings-read with 671 set, power cycle, dial on the saved frequency.
2. Finding 2, KEY_DONE after the scan acts: fork 8375f317, main c9d16f55. `oproto_keydone_due(d, turn_left, key_up, long_seen, queued)`: never while `Pmr171UiKeys_Queued()` (a UK_TURN or key event not yet applied); a press or release once `lk_code` is up and the last scan has no link key down, in its release debounce or in the double-press wait (`Pmr171Keys_LinkScan`, `PMR171_LINK_BUSY`, set at the end of `Pmr171Keys_Scan`); a hold at the scan's long (`PMR171_LINK_LONG`), no longer on a timer. Tests: `test_oproto` `t_keydone`, new `test_linkkeys_glue` (the glue's `key_msg`, `link_keys_*`, `keydone_*` taken out by awk, as `test_setstate_glue`). The scan side (`pmr171_keys_glue.c`) has no host test: no harness builds that file.
3. Finding 3: `link_keys_hello` drops the port's own held KEY_DONE unsent, then lets go as before when it had control. Test: `test_linkkeys_glue` hello rows.
4. Finding 4: `link_keys_off` sends KEY_DONE for a held answer already due (`keydone_due_now`), ERROR 7 only for a key not acted. Test: control-end rows.
5. Finding 5: a RELEASE of a code other than the held `lk_code` is answered at once. Test: release rows.
Mutants (each line out, `$CLAUDE_JOB_DIR/tmp/rf2-x/mut.py`): queued out, long_seen out (test_oproto fails); scan busy out, glue queue out, hello take out, control-end due out, stray release out (test_linkkeys_glue fails). All 7 fail.
Not changed: `link_keys_off` while a link press is down still lets the key go, so the scan's release can still give a short press after the ERROR 7 (as before these fixes).

## Checks
Pending: builds, pytest pmr171.

## Next
Builds `firmware-pmr171` and `firmware-pmr171-rx` on fork 8375f317 / main c9d16f55, then pytest, then the report's checks.
