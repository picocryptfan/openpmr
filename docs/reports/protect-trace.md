# protect-trace: what the stock does at the SWR, PA temperature, battery and TX timer limits

Job of 29 Nov 2026, branch `protect-trace`, docs only. Read with `tools/stock-ana.sh` on the SWD backup's app; addresses are the stock's, no listings committed. Brief: `docs/briefs/protect-trace.md`.

## 1. SWR (VSWR-THRESHOLD, `ts+0x455`)
- Where: in the SWR computation (`0x08046866`), after each new SWR result (`swrm+0x20`). Skipped when the setting is 1 (OFF) or `ts+0x142` is set (the VSWR scan's keyed flag, settings-trace-5) (high).
- Count: SWR above the setting adds 1 to a byte (`0x24016f82`); a result at or under it clears the byte. At 25 in a row it trips and clears the byte (high). How often a result comes: not traced (one per averaged meter reading, as in UHSDR). No forward-power floor before the compare, unlike UHSDR; low forward power already gives SWR 1 (adc-meters) (medium).
- Trip: both PA bias DAC channels set to 0 (`0x08045578` channel 1, `0x08045582` channel 2, 8-bit; HAL_DAC_SetValue by its arguments, medium), then `0x0806d1a0(0)`: PB1, PA9 and expander pins 3 and 4 low, the same call the unkey makes (`docs/hardware-reference.md`). Sets `swrm+0x3d` and redraws the status text, which shows VSWR-HIGH first (read from `ts+0x5d`; the link from `+0x3d` not traced, low) (high for the calls).
- Not done: no unkey (the radio stays in TX with the PA path off) and no power step (UHSDR's PA_LEVEL_MINIMAL call is absent) (high). Output stays off until the next key-up turns PB1 or PA9 back on (`0x0806d1a0(1)`) (medium; where `+0x3d` is cleared not found).
- Post-step `0x0805cb60`: on bands `ts+0xab` 0-5 only, an SWR from 1.0 to under 1.5 is multiplied by 0.8 (the caller floors at 1); other readings pass unchanged. It only lowers readings near 1 (high).
- Per-band words in `0x24017014` (the stock's own settings block, which also holds VSWR-TUNER and the power settings): u16 at `+0xc + 2*band` scales SWR by value/100, applied unless SWR > 8 on bands above 1 (high for the code); the per-band forward scale (index 0x130 + band, adc-meters) multiplies forward W by 1 + (value - 100)/100. Both look like per-band trims in percent, 100 = none (guess); ids and menu not traced.

## 2. PA temperature
- `ts+0x1ce` bit 2 set above 70 degC, cleared at or below 64 (6 degC hysteresis; adc-meters, high). Fixed in code, not a setting.
- Effect: TX refused at the next key-up. The power-state bits drive the TX-refuse bit `ts+0x1e1` bit 1 through `0x0804ac30`, which changes it only while not transmitting (`ts+0xaf` 0); the keying path keys only with `ts+0x1e1` zero (settings-trace-4). The status text shows HIGH_TEMP when bit 2 is the only power-state bit, else NO TX (medium: the call passing bit 2 to `0x0804ac30` not seen; the battery bits' calls are).
- No unkey and no power step while keyed found (medium). The fan rule is separate (settings-trace).

## 3. Battery
- Low: `ts+0x1ce` bit 1 set below 5.50 V (also tests `ts+0x5a` 0 and `ts+0x5c0`), cleared above 5.51 V; each change calls `0x0804ac30` (1 set, 0 clear): the next key-up is refused with LOW_VOLTAGE (high for the compares, medium for the effect; values in adc-meters' units, meaning low).
- High: bit 0 set above 17.51 V when the band check `0x0804ee70` is true, else above 18.01 V; HIGH_VOLTAGE shown (medium for which band gets which).
- UHSDR's low-battery power-down (`ts+0x1d0`, after 60 s) also runs (adc-meters). No power step-down found (medium).

## 4. TX timer (TOT-TIMER, `ts+0x5b6`)
- `0x080578f4`, once a second: counts (byte `0x24033e08`) only while `ts+0xaf` is 1 (transmitting) and byte `0x24017014+0` is 0 (meaning not traced); any other second clears it, so the count restarts at each key-up (high). 61 (OFF) or more: no count.
- Past the limit: unkey (`0x08094370`). With the band check `0x0804ee70` false (HF, by hardware-reference's guess) only at power level index 0 (FULL, `ts+0x128`); with it true, at any level (high for the code, medium for the meaning).
- No warning before the unkey found (medium). After it, when byte `0x2405e1ec+1` is 1 and `+0` is nonzero, `0x08072c02` runs (not read, perhaps a tone; low). Nothing in the timer blocks the next key-up; whether a held PTT keys again is the PTT handler's (not traced).

## Fork's change list
- SWR: setting VSWR-THRESHOLD (OFF, 2-10, default OFF, id 426); 25 results in a row over it; on trip PA bias 0 and the TX enables off, VSWR-HIGH shown, held until the next key-up; skipped during the VSWR scan. Improvement to decide: also unkey, so the radio isn't left keyed with no output.
- PA temperature: fixed bound, 70 degC on and 64 off, a hardware bound, not a setting; refuses key-up. Improvement to decide: step power down or unkey while keyed.
- Battery: low 5.50/5.51 V and high 17.51/18.01 V by band, hardware bounds, not settings; refuse key-up. UHSDR's low-battery power-down stays its own setting.
- TOT: setting TOT-TIMER (40-60 s, 61 OFF, default 60, id 39); counts only while keyed, resets at unkey. The stock's HF-at-FULL-only rule: carry it or apply at every level (decide; recommend every level).
- Status texts: VSWR-HIGH, HIGH_TEMP, LOW_VOLTAGE, HIGH_VOLTAGE, NO TX, through the TX check in `docs/reports/tx-policy.md`.
- Per-band SWR and forward trims: calibration, ids to trace; ours passes x1. Post-step: display only, not needed.
- Model ids: the band check picks thresholds (high voltage, TOT), so these go in the per-model tables.

## Not found
Where `swrm+0x3d` is cleared and how it reaches `ts+0x5d`; the SWR result rate; the call passing bit 2 to `0x0804ac30`; `0x08072c02`; byte `0x24017014+0` in the timer; the per-band trims' ids.

## Commits and checks
- `6e08779`: this report and `docs/stock-firmware.md` § 3 (VSWR-THRESHOLD and TOT-TIMER cells, a TX protection row). Checks on `6e08779`: `make -s -C firmware check test` exit 0, every suite ok (0 failed); si5351 and flash store skipped (no `uhsdr/` in the worktree), as on the base. 30 of 34 calls. No device, no build, no fork.

Next: none for this job; a short trace job could settle the not-found list (about 15 calls).
