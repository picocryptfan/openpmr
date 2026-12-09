# swr-power: the SWR sweep at the stock's scan power, "no reading", and a refused key-up's reason (9 Dec 2026)

## The stock's scan (SWD dump's app, `tools/stock-ana.sh`)
- Key helper `0x08057234`: on start (scan flag `ts+0x5b0` set, keyed flag `ts+0x142` clear) saves mode `ts+0xb3` and level `ts+0x128`, sets mode 2 (`0x080550bc`), steps the level once when 0 (`0x080572a8`), keys through `0x08050d6c`, which toggles `ts+0x142` (`0x08047784`) and runs the tune step `0x0805d7f0` only with a non-zero argument on HF (high for the code).
- Power: the HF rule `0x08045978`, `0x08045d0c`-`0x08045d1a`: either flag set skips the step factor, so f = row[band] / 100 x 0.55 (cap 0.55), the band's full drive; our full level gives the same by that rule (high for the code). Its watts on this radio, and the scan's drive on VHF/UHF and other models: not known.
- Dwell: next point at each new SWR result (`docs/stock-firmware.md` VSWR row, medium, not re-traced). Floor: under 0.05 W forward the stock's SWR is 1, no "no reading" (`docs/reports/adc-meters.md` line 37, not re-traced).

## What changed (main cc64d37f, fork 0c7d5c42, branch `swr-power` in both)
- Power: `firmware/swrsweep/swrsweep.c:226` `sws_scan_level`: full where the stock's HF rule drives the band (`Pmr171EepromCal_HfFactor` 1), else the lowest step. Fork `pmr171_swrsweep_glue.c:61-63` keys at it, checked every keyed tick (`power_is_scan`). The SWR trip stays held while keyed, as before and as the stock does.
- No reading: `swrsweep.c:192` a pass with no point over 0.25 W stops with "No SWR reading: power too low", live sweeps too (my default). Fork `pmr171_uiapps_glue.c:1842` strip "no reading, <band>", `:1866` the message in the plot.
- Never keyed (owner, e42f6058): the sweep keys with `RadioManagement_Tune(true)` (`radio_management.c:653`); a refusal in the TX switch (`radio_management.c:1303-1339`: policy, txprotect, the not-known gate) notes a `TXR_` reason, and the sweep then stopped as "TX dropped" with no reason shown (`swrsweep.c` old UNKEYED stop). Which check refused on the radio: not known (`pmr171_txr_last` over SWD after a sweep settles it). Now `swrsweep.c:152-157` stops with `SWS_STOP_REFUSED` and the refusal table's text (`txr_text`, glue `:93`), shown in the strip and plot (`pmr171_uiapps_glue.c:1844`).
- Panelsim scene `vswrnoread` (forward 0.1 W): added, not run.

## Tests
- `test_swrsweep` 75 checks, 0 failed; `test_uiapps` 59013, 0 failed. `test_unread` changed on purpose (it asserted "done" for a sweep with nothing read). Code taken out: the no-reading stop, 3 fail (lines 170, 172, 180); `sws_scan_level` always lowest, 1 fails (195); the refusal branch, 1 fails (206).

## Checks (main cc64d37f + fork 0c7d5c42)
- `firmware-pmr171`: rc 0, warnings 36, errors 0, layout ok, pins ok, bank 1 71,988 B free (floor 65,536). ELF `build/flash/swr-power-0c7d5c42.elf` (main checkout), exists.
- Not run (out of calls): `firmware-pmr171-rx`, panelsim, `node --test web/test/`, `make -s -C firmware check test`.

## Owner
- The sweep now keys at the band's full drive, as the stock's scan does, with the SWR trip held while keyed: confirm before the next sweep key-up.

## Next
- Run the four checks above on these commits; a panelsim look at `vswrnoread`.
