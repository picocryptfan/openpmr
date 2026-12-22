# tx-error-wait: no 3 s wait at the TX switch on the PMR-171

Branch `tx-error-wait`, from `ab-copy-keyed` at 050ee8bc (#177). Code commit b67088a4.

## The change
- `UiDriver_ShowTxErrorMessages` (`ui_driver.c`), under `PMR171_BOARD`: the "PA TX Power Factor is 0" text (and the two bias texts, which can't come up there: `no_bias` is `false` on the PMR-171) goes on the message line through `UiDriver_ShowTxProtect`, as #177 does. No `HAL_Delay(display_time)` (3000 ms, 1000 ms in menu mode), no spectrum clear and re-init: the main loop clears the line after 1 s (`UI_NOTE_HOLD_MS`, `uitime_note_due`). Builds without `PMR171_BOARD` keep UHSDR's code.
- Besides the wait, the function only shows text, on every build: it neither refuses nor ends a key-up, and changes no setting. Its tests (TX not disabled, power factor 0, the menu-mode and tune cases that pick the text or none) are unchanged.
- One display difference: when no text is picked (menu mode, tune, bias set), the old code still cleared and redrew the spectrum; on the PMR-171 it now draws nothing. The text shows for 1 s instead of 3 s.

## Other waits on the TX switch path (on b67088a4, not changed)
- `ui_driver.c:1380`: `UiAction_CopyVfoAB`'s 3 s note, upstream builds only (#177 removed it on the PMR-171).
- `pmr171_txcarrier_glue.c:153`: `TXC_OP_WAIT`, the key and unkey sequence's own timed steps (lengths from the sequence table; not a message wait).
- `pmr171_txcarrier_glue.c:175`: 1 ms between unkey retries.
- `pmr171_rfpath_glue.c:42`: `Pmr171RfPath_Wait`, the RF path's wait hook; whether it runs at the TX switch was not traced.
- No `HAL_Delay` in `pmr171_txswitch_glue.c`, `pmr171_txprotect_glue.c` or `radio_management.c`.
- `ui_driver.c:7150` (save configuration, 3 s) runs in RX only, not at the TX switch.

## Tests
- Host test: none. As `docs/reports/ab-copy-keyed.md` says, the `firmware/` host tests don't build `ui_driver.c`, and panelsim would need a new scene and stubs to show the wait is gone.
- Builds through `tools/build-uhsdr.sh` on b67088a4: `firmware-pmr171` rc=0, 36 warnings, 0 errors; `firmware-pmr171-rx` rc=0, 36 warnings, 0 errors (the same counts as #177's report). Flash guard 59 checks, 0 failed, each. Upstream (non-PMR) build not run.
- No radio.

## Next
A radio check that the text shows on the message line and PTT's release ends TX at once needs a way to make the power factor 0 at a key-up; none was looked for in this job.
