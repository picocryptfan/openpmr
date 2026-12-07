# tx-review: the TX path before the first key-up

Read-only review, 7 Dec 2026, of main `05c2f317..ba056627` (firmware) and fork `04e75e15..11821965`. No build, no radio. Brief: `docs/briefs/tx-review.md`. The 29 Nov review that was in this file is now `tx-review-2026-11-29.md`. Count: 0 high, 1 medium, 3 low. A key-up at low power is safe to try, with the steps at the end.

The brief says TX lock defaults on; the code (`firmware/txpolicy/txpolicy.h:13`) and `CLAUDE.md` say off by default. It is still off and its check is unchanged.

## Findings

1. Medium, confirmed by reading. The `.` hold's carrier has no quick stop. `RadioManagement_HandlePttOnOff` ignores PTT while `ts.tune` is set (`uhsdr/.../ui/radio_management.c:1679`), so only another `.` hold, the TX timer, a txprotect trip or a refused recheck ends it. The TX timer defaults to 60 s, but 61 means off (`ui_configuration.c:458`), and then the carrier has no time limit. It goes out at the current power level, not a low tune level: `ts.tune_power_level` defaults to keep current (`ui_configuration.c:283`), and the power level defaults to `PA_LEVEL_MEDIUM`. Smallest fix: in `carrier()` (`pmr171_uikeys_glue.c:569`), a PTT press or any key ends a carrier the `.` hold started, plus its own limit (30 s, say) that holds whatever the TX timer is set to.
2. Low, confirmed by reading. If the TX switch refuses `RadioManagement_Tune(true)` (a txprotect latch after a trip, Hop, Crypt), `ts.power_level` stays at the tune level and `power_temp` is never put back (`radio_management.c:580-588`). The `.` hold reaches this: `carrier()` checks only the policy first, not txprotect. If the tune power is set above the user's level, the next PTT goes out at the higher level. No effect at the default (keep current). Fix: in `Tune(true)`, when `ts.txrx_mode` is not TX after the switch, set `ts.power_level = ts.power_temp`.
3. Low (not working, but safe), confirmed by reading. The panel's FT8 CQ and answer never key up. `ft_send` passes port -1. `send_tick` sets `link_up = Pmr171Oproto_InControl(-1)` (`pmr171_ft8_glue.c:278`), which is 0 for a port below 0 (`pmr171_oproto_glue.c:202`), and `fx_run.c:101` halts the run with `FXR_S_LINK_LOST` on its first tick. Meanwhile the panel says "Calling CQ". Fix: `link_up` is 1 when `run_port < 0`. Before that goes in, give the panel a stop key: today only PTT, a mode change or the 6-step watchdog ends a run, and CQ has no count limit (`cq_max = 0`).
4. Low, likely. A `.` hold during a tuner tune calls `Tune(false)`, but the tuner engine keys again on its next tick (`pmr171_tuner_glue.c:300`). This can't happen today: `PMR171_TUNER_RELAYS` is defined nowhere, so `TUN_RELAYS_ON` is 0, and the long TUNE hold (now reached in the TX image) answers "Tune held off: relays untested". Fix: `carrier()` refuses while a tuner tune or an SWR sweep runs.

## Checked, no finding

- Key-up paths: PTT, CAT, the link, VOX, the keyer and CW text, FT8, the `.` hold and the tuner all key up through `RadioManagement_SwitchTxRx`. Its TX branch runs `Pmr171TxPolicy_KeyUp` (and through it `txp_check_tx_cal`, board, then calibration, then the policy), and then `Pmr171TxProtect_KeyUp` (`radio_management.c:1160-1170`). A refusal leaves the radio in RX. While keyed, a frequency move asks the policy again (`:740`, and `Pmr171TxRecheck` at `:1029`), and a refusal or a trip unkeys a tune through `Tune(false)`. The long 1-4 hold and the FT8 send line only show a message.
- Calibration: the type comes from the table only when byte 0 is 0xFF and byte 1 is in use, and only on PMR-171 variant 2 (type 16). The type doesn't change where the ids sit. Values are read as big-endian u16, as before. On a blank-type chip, one value out of range drops the whole import, and TX stays refused (`TXP_REFUSED_NO_CALIB`). Ranges: PA bias and CW bias 0-70, power rows 0-220, band bias 0-100 (the DAC gets twice that, at most 200), dBm -100 to 100. Each lets 0 through, which only lowers output. The chip is only read (`Pmr171I2c_EepromRead`), and the store writes go through `ConfigStorage_WriteVariable`, as before (its flash sectors were not checked again here). On a typed chip, an id out of range keeps UHSDR's default and still counts as loaded. That isn't this unit.
- Protections: the txprotect tick counts `ts.tune` as a key request, so the SWR trip, PA temperature, supply and TX timer apply to the carrier and to FT8 as they do to PTT. The dBm offset change affects only the receive S-meter.

## Before the first key-up (owner)

1. Set the TX power to the lowest step, and the tune power to the lowest step too (not keep current).
2. Leave the TX timer at 40-60 s, not off.
3. Key up with PTT first. Use the `.` carrier only after that, and end it by holding `.` again: PTT won't stop it.
