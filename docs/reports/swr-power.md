# swr-power: the SWR sweep at the stock's scan power, and "no reading" (9 Dec 2026, in progress)

## The stock's scan (SWD dump's app, `tools/stock-ana.sh`)
- Key helper `0x08057234`: on start (scan flag `ts+0x5b0` set, keyed flag `ts+0x142` clear) saves the mode (`ts+0xb3`) and level (`ts+0x128`), sets mode 2 (`0x080550bc`), steps the level once when it is 0 (`0x080572a8`), keys through `0x08050d6c` (high).
- Keyer `0x08050d6c`: toggles `ts+0x142` through `0x08047784`; runs the tune step `0x0805d7f0` only with a non-zero argument on HF (`0x0804ee70` false) (high for the code).
- Power: the HF rule `0x08045978` at `0x08045d0c`-`0x08045d1a`: either flag set branches to `0x08045d26`, skipping the step factor, so f = row[band] / 100 x 0.55 (capped 0.55): the band's full drive, which our full level gives by the same rule (high for the code). The watts it makes on this radio: not known (a wattmeter reading would settle it). VHF/UHF and other models: the scan's drive not traced.
- Dwell: the next point at each new SWR result (`docs/stock-firmware.md` VSWR scan row, medium; not re-traced). Floor: under 0.05 W forward the stock's SWR is 1 (`docs/reports/adc-meters.md` line 37), no "no reading" shown (not re-traced).

## What changed (main and fork branch `swr-power`)
- `firmware/swrsweep/swrsweep.c:221` `sws_scan_level`: full level where the stock's HF rule drives the band (`Pmr171EepromCal_HfFactor` 1), else the lowest step. Fork `pmr171_swrsweep_glue.c:58-60` keys at it; `power_is_lowest` renamed `power_is_scan` (checked every keyed tick as before). The SWR trip stays held while keyed, as before and as the stock does: at full drive this matters, see Owner.
- `swrsweep.c:187`: a pass with no point over 0.25 W (`SWS_MIN_CALC_W`) stops with `SWS_STOP_NO_READING`, "No SWR reading: power too low", live sweeps too (my default: no point keying on). Fork `pmr171_uiapps_glue.c:1842` strip "no reading, <band>", `:1864` the message in the plot.
- Panelsim scene `vswrnoread` (forward 0.1 W): added, not run yet.

## Tests
- `test_swrsweep` 73 checks, 0 failed. `test_unread` changed on purpose: it asserted `SWS_STOP_DONE` for a sweep with nothing read, the behaviour the brief replaces. Taking out the stop at `swrsweep.c:187`: 3 checks fail (lines 170, 172, 180); returning the lowest level always in `sws_scan_level`: 1 fails (line 195). `test_uiapps` 59013 checks, 0 failed.

## The sweep never keyed (owner, e42f6058): cause not known yet
- Key path: the glue's tick keys with `RadioManagement_Tune(true)` (`radio_management.c:653`); a refusal in `RadioManagement_SwitchTxRx` (`radio_management.c:1303-1339`: policy, txprotect, the not-known gate `Pmr171TxSwitch_KeyUpRefused`) notes a `TXR_` reason (`Pmr171TxRefuse_Note`); the sweep then stops as `SWS_STOP_UNKEYED`, "TX dropped", without the reason. Which check refused on the radio is not known: `pmr171_txr_last` read over SWD after a sweep would settle it.

## Owner
- The sweep now keys at the band's full drive, as the stock's scan does, with the SWR trip held while keyed. Confirm before the next sweep key-up.

## Next
- Show the refusal's text on a never-keyed sweep (`pmr171_txr_count` changed since the key-up: `txr` text in the strip), with a test that fails before; then the checks of the brief (builds, panelsim, web, `make check test`).
