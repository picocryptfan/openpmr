# adc-meters: battery, PA temperature and SWR inputs

Brief: `docs/briefs/adc-meters.md`. Stock image: the SWD backup's app (offset 0x20000, linked 0x08020000), traced with `tools/stock-ana.sh`. Confidence: high (code read, constants read), medium (one anchor or a role read from UHSDR's matching code), low (guess).

## Commits

- `5ff2c65` (here): `firmware/meters/` (meters.h, meters.c), `test/test_meters.c`, Makefile.
- `0da76b4e`, `05ffa8fb` (fork): `drivers/pmr171/pmr171_meters_glue.[ch]` (int returns: UHSDR's bool is an int, and the first build failed on C99's); adc.c, the two UHSDR hooks, the full allow-list, Makefile.
- docs: `docs/pin-map.md` rows PB0, PC0, PF8, PF9; `docs/hardware-reference.md` Power and the peripheral map.

## The ADCs (stock)

- ADC1 (handle `0x24001ef0`, init `0x0802f15c`): async clock / 8, 12-bit, no scan, one conversion, not continuous, software start, overrun overwrites, independent mode; channel 3 (PA6), sampling 1.5 cycles. No DMA, no interrupt (high).
- ADC3 (handle `0x24001e8c`, init `0x0802f1f8`): the same, end of each conversion; channels 1, 7, 10 at ranks 1-3, but with scan off only rank 1 counts (high).
- Both started once at `0x0806cb14`. Every read goes through `0x0806ccc2(hadc, ch)`: set the channel at rank 1, sampling 1.5 cycles, start, poll (10 ms), read 16 bits (high). So the init's channel list does not matter: each read picks its channel.
- The MSP init (`0x0802f2bc`) sets PA6 and PB0 analog for ADC1, PF9, PF8 and PC0 for ADC3 (high, from pin-map).

## Inputs and roles

| ADC, ch | pin | role | read by | confidence |
|---|---|---|---|---|
| ADC1 3 | PA6 | battery voltage | `0x08056728`, 32 samples summed | high |
| ADC1 9 | PB0 | PA temperature (NTC); the fan rule's input | `0x08056728`, same 32 | high |
| ADC3 1 | PC3_C (ADC3_INP1; analog-only pad, no GPIO set-up) | forward power | `0x08046638` (5 samples), `0x0805cf90` | high (channel), medium (pin, role) |
| ADC3 2 | PF9 | reflected power | the same | high (channel), medium (role) |
| ADC3 7 | PF8 | hand mic keys | `0x0806db50` (`0x0806daf0` only sets the two pins up) | high |
| ADC3 10 | PC0 | hand mic keys | the same | high |

Roles of ADC3 1 and 2: the sums go to UHSDR's SWR meter struct (`0x24016fc0`: forward sum +0, reflected +4, forward W +8, reflected W +0xc, dBm +0x18/+0x1c, SWR +0x20, count +0x2a, sensor null +0x2b, coupling per band +0x2c), forward first, no swap flag.

## Conversions (stock)

- Reference: 2.5 V on every ADC path (the temperature and power code multiply by 2.5; the battery's 525 = 2.5 V x 21 x 10) (high).
- Battery, in 10 mV: `v = ((avg * (cal + 900)) >> 12) * 525 / 100`, avg = sum / 32, cal = VOLTMETER id 178 (default 100: x1.000). So V = counts / 4096 x 2.5 x 21: a 21:1 divider, full scale 52.5 V (high for the arithmetic, medium for the divider).
- PA temperature: `u = avg / 4096 x 2.5`; `R = 2000 x u / (2.5 - u)`; `1/T = 1/298.15 + ln(R / 10000) / 3435`; degrees = T - 273.15, cut to an unsigned 16-bit (below 0 reads 0). A 10 kohm NTC, B 3435, to ground, 2 kohm up to the 2.5 V reference (high for the arithmetic).
- Power (UHSDR's mcHF curve, unchanged): `u = sensor_null + avg x 2.5 / 4095`, sensor_null = (byte - 100) / 1000; u <= 0.05: `P = -0.0338 + 5.0258u - 106.61u^2 + 853.16u^3`, else `P = 0.01209 + 0.8334u + 1.569u^2`; P < 0 clamps; `dBm = 10 log10(P) + 30 + c`; W = 10^(dBm/10) / 1000. c = 0 for forward; for reflected c = (coupling[band] - 100) / 10 (the coupling ids 91-96, 311-312, medium). Forward W is then scaled by 1 + (u16[0x130 + band] - 100) / 100 from the struct at `0x24017014` (id not traced, low).
- SWR: forward < 0.05 W: forward 0.01 W, reflected 0.001 W if under 0.02 W, SWR 1. Forward >= 0.08 W and above reflected: reflected less 0.1 x forward if that stays above 0, else less 0.05 x forward if above 0; SWR = (1 + sqrt(r/f)) / (1 - sqrt(r/f)), then `0x0805cb60`, floored at 1. Reflected >= forward and reflected > 0.5 W: SWR 14. Capped at 14 (high).

## Thresholds (stock)

- Low battery: UHSDR's low-power setting (byte ts+0x1d0: bit 7 on, bits 0-6 + 30 in 0.1 V); below it a flag is set, and after 6000 ticks (60 s) the power-down `0x0805624c(1)` (the settings-save path, start-trace) runs (high for the compare, medium for the action).
- Battery also compared at 5.50 V, 17.51 V and 18.01 V (in 0.1 mV: 55001, 175099, 180099) feeding power-state flags at ts+0x1ce bits 0-1 (high for the values, low for the meaning).
- PA temperature: above 70 degC sets ts+0x1ce bit 2; at or below 64 clears it (high); what bit 2 stops is not traced. The fan rule takes the same temperature (`0x0806d6b8`, settings-trace).
- High SWR in TX: when the SWR protection setting (byte ts+0x455) is above 1 and SWR exceeds it for 25 meter cycles in a row, the stock calls `0x08045578`, `0x08045582`, `0x0806d1a0(0)`, sets the high-SWR flag (+0x3d) and redraws (high for the count, medium for the calls: UHSDR's PA bias off and power to minimum).

## What the fork reads now (PMR171_BOARD only)

- adc.c: ADC1 and ADC3 not continuous (as the stock), ADC3's init channel 1; MSP sets PB0 (ADC1) and PF8, PF9, PC0 (ADC3) analog; the full allow-list gains those four, analog only.
- `Pmr171Meters_Read(adc, ch)` does the stock's read; `UiDriver_HandleVoltage` and `RadioManagement_UpdatePowerAndVSWR` return the glue's: pwmt.voltage (10 mV, id 178 applied), swrm forward/reflected W and dBm and SWR (sensor null and coupling from swrm). `Pmr171Meters_PaTempC()` gives the PA temperature or unknown, for settings-fork's fan rule.
- Read only: UHSDR's low-battery power-down and SWR protection are skipped on this board; no TX-side pin is touched. ADC2 is left as it was (initialised and started, no pin).

## Not followed (left out of the module)

- `0x0805cb60`, applied to the SWR after the formula: not read. The TX branch that caps SWR by a per-band u16 at `0x24017014` (+4, index band + 4) and the per-band forward scale (index 0x130 + band): ids not traced, the glue passes x1. Negative bridge power: the stock's fallback value at `0x08046614` not read; ours gives 0 W and -99 dBm.
- Defaults chosen: temperature range -40 to 125 degC (outside: unknown); sampling kept at the stock's 1.5 cycles; ADC2 left as UHSDR sets it.

## What an SWD read (read-only) would settle

The VOLTMETER, sensor-null and coupling values in use; SYSCFG_PMCR (whether PC3_C is split from PC3); the ADC1/ADC3 registers at run time (channel, sampling); the byte at ts+0x455 (SWR limit) and +0x1d0 (low battery).

## Checks (here `c0c9f35` + report, fork `05ffa8fb`)

- `make -C firmware check test`: all pass, meters 0 failures (on `5ff2c65`).
- `firmware-pmr171`: rc 0, 39 warnings, none in the changed files (base count not measured here; older reports say 37); layout, EEPROM and full pin checks pass (42 pins, PB0 PC0 PF8 PF9 added). `firmware-pmr171-negtest`: pin check fails all 5 cases. `firmware-pmr171-boot`: 4 warnings, checks pass. `both`: 5 and 40 warnings.
- `tools/pinmap/check.py`: did not run ("needs the OVI40 config and the reference ELF").
- **panelsim fails: 2/5 scenes.** Its main build links ui_driver.c and radio_management.c with PMR171_BOARD and has no `Pmr171Meters_HandleVoltage` or `Pmr171Meters_UpdatePowerAndVSWR` (2 undefined). Caused by this change. Budget ran out before the fix.

## Next

Give panelsim the two functions: find where `tools/panelsim/` lists its fork sources and stubs (`grep -rn "pmr171_" tools/panelsim/*.py | head`), and add stubs returning 0 (no reading) or the glue with an ADC stub; rerun `tools/panelsim/check.py` for 5/5. Then pinmap with its inputs, and the warning count against a base build of `origin/pmr171`.
