# Stock V3.7.6: closing a few "not known" cells

Running addresses are from the V3.7.6 image (base `0x08020000`); the `ts` base is `0x2403e784`. The V3.7.2 reports' field offsets match; where an absolute address relocated it is noted. Read in the code, not checked on a radio.

## The config byte `0x24017014` byte 0 = calibration-screen selector

The tuner's TUNE handler bypasses when this byte is non-zero. It is the factory calibration/adjust active-screen selector: `0` = normal operation, nonzero `1..10` = which cal page is open.

- In V3.7.6 the store base relocated to `0x24018628` (upstream `stock-376-pins.md` already reports this base). The TUNE handler `x_Tuner_ShortKey` (`0x0805dac4`) reads byte 0 at `0x0805dada` (`ldr =0x24018628` / `ldrb` / `cbz`): non-zero clears the band match and sets tuner state `ts+0x143` = 2; zero sets state 0 — the documented behaviour.
- Writers are only cal code: `x_Cal_ToggleScreen` (`0x0804881c`) sets a page on entry and 0 on exit; `x_Cal_HandleKey` (`0x08049b40`) cycles it `0..10`. Readers gate "are we in a cal page": the meter / voltage / dBm draws, the power+VSWR update, the VSWR/FREQ sweep task, the key/PTT/encoder handlers, the TX-timeout task and the TUNE handler.
- The `6` that `settings-trace-2` saw is the hot PA-adjust page: `x_Fan_Control` (`0x0806f170`) compares byte 0 to 6 and forces the fan on. So byte 0 is not a fan setting (the fan-start temperature is a separate field); it only tells the fan a hot cal page is open.
- So `settings-trace-2`'s "radio state byte `0x24017014` ... is 1 (keyed)" is a mislabel: the `1` it saw during the VSWR/FREQ sweep is the cal-screen selector (the sweep is itself a cal page), not a keyed flag.

## No warning after a TX unkey

A normal PTT release and a TOT-timer expiry both return to RX with no message.

- The RX transition `RadioManagement_SwitchTxRx` (`0x08047c20`) and `UiDriver_TxRxUiSwitch`'s RX branch (`0x0805205c`) touch only hardware and redraw; neither calls the TX-message routine. Only the TX-entry branch calls `UiDriver_ShowTxErrorMessages` (`0x08051eec`, from `0x0805204c`).
- `x_Tx_TimeoutTask` (`0x08058150`) at the limit calls the PTT release (`0x08095c54`) with no message; it skips counting while byte 0 of the config block is non-zero (the cal-screen case above).
- The only TX banner (NO TX / OUT-BAND / HIGH_TEMP / LOW- or HIGH-VOLTAGE / VSWR-HIGH ...) fires on a refused keydown or mid-TX (the VSWR trip in `RadioManagement_UpdatePowerAndVSWR` `0x08046e30`), not after release.
