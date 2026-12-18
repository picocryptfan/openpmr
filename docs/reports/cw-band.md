# cw-band: why CW power falls below FM on some bands, from the code (16 Dec 2026)

Brief `docs/briefs/cw-band.md`. Static reading of this worktree's `firmware/` and its `uhsdr/` copy. No radio, no SWD, no build, no code change. Figures: `docs/reports/power-run-16dec.md` (step 25, CW over FM in watts: 40 m 0.40, 12 m 0.40, 80 m 0.81, 17 m 0.82, 160 m 0.86, 20 m 0.71, 10 m 0.74; 30 m and 15 m not usable, the tuner did not tune).

## Result
Nothing in the code makes CW weaker than FM on some bands and not others. Every value that changes with the band is taken from the frequency alone, the same for CW and FM. The values that differ between CW and FM are the same on every band. One switch differs by mode in the RF path: the HF strobe of the group-0 relay latch, held low in CW. What it drives is not known, so whether its loss changes with frequency is not known either. No fix: the code alone proves no cause.

## 1. Values in the CW and FM drive paths that change with the band or the frequency
| Value | Where | CW against FM |
|---|---|---|
| Power factor: the band's row / 100 x 0.55 x step / 25 (variant A 2) | `radio_management.c:518-522` (`Pmr171EepromCal_HfFactor`, `pmr171_eepromcal_glue.c:99-115`), rule `eepromcal.h:301-304` | Same: takes the TX frequency and the step, no mode |
| I/Q gain trim per frequency, 5 points (3.6, 14.1, 21.1, 28.1, 29.65 MHz), interpolated | `audio_management.c:28-36`, `:227-238`; used `tx_processor.c:312-324` | CW takes the TRANS_OFF set, FM TRANS_ON. I = 1 + a, Q = 1 - a (`audio_management.c:185-189`), a at most 127 / 2731 = 0.047: the wanted sideband's amplitude is (I + Q) / 2 = 1 at any a |
| I/Q phase trim per frequency | `audio_management.c:216-225`; `audio_driver.c:1736-1758` | CW TRANS_OFF, FM TRANS_ON; at most 127 / 2000 = 0.064 of one channel mixed into the other: changes the wanted level by under 0.01 dB |
| Low-pass and band-pass filters, exp 2 band bits, drive DACs | `radio_management.c:1094`, `:1849-1853`; `txswitch.c:218-227`; `txsw_drive` (`txswitch.h:139`) | Same: by frequency; CW adds the sidetone only in its SHIFT modes (`txcarrier.c:93-97`), under 1 kHz |
| BK4819 TX frequency: dial + TX IF (+ CW offset) | `txcarrier.h:123` `txc_bk_hz`, `txcarrier.c:93-97` | Within 1 kHz of each other |
| CLK2 (the exciter's LO): 4 x (TX IF + offset) | `txcarrier.c:281` `txc_si_offset` | CW offset 0 (zero IF); FM +-6 or 12 kHz, cancelled by the DSP's translate, so FM's IF signal sits at the TX IF and CW's at the TX IF +- the pitch. Same CLK2 on every band |
| FM path from 28 MHz (BK4819 direct, no IF) | `txcarrier.h:31`, `txcarrier.c:26` | FM only: 10 m FM goes this way if the owner's FM ran at 28 MHz or above (frequency not recorded); CW never does |

Values the same on every band that differ by mode:
- Gain compensation: CW 1.0 (`tx_processor.c:965`, `:1023`), FM 0.875 (`:531`, `:1065`). CW's I/Q is 1.143 x FM's (+1.16 dB, 1.31 x the power if linear): the opposite of a shortfall. Read in code, high.
- Baseband frequency: CW is a tone at the sidetone pitch (default 750 Hz, `uhsdr_board.h:371`; `tx_processor.c:895-915`); FM at the translate offset (`:600-617`). A high-pass between the codec and the exciter would cut CW on every band alike. The analog path is not traced: not known.
- HF strobe: in CW (not an SWR sweep, `pmr171_txswitch_glue.c:118`) the group-0 strobe (exp 5 bit 14) stays low the whole key-up, so code 5 (`txswitch.c:59`) is never latched with a rising edge (`txswitch.c:204-210`); FM pulses it. As the stock (cw-drive-2 finding 2). What code 5 drives: not known (`docs/hardware-unknowns.md` rows 3 and 45: codes 4-7 match none of relays 0-3's codes).

## 2. Prediction per band
CW at the same factor should give about 1.31 x FM if nothing else differs. Measured 0.71-0.86 on the better bands: about 2.3-2.7 dB short on every band, and about 3 dB more on 40 m and 12 m.

| Candidate | 40 m, 12 m (0.40) | 80 m, 17 m (0.8) | How sure |
|---|---|---|---|
| I/Q gain and phase trims | No: under 0.01 dB on the wanted signal | No | Read in code and arithmetic, high |
| Gain compensation 1.0 against 0.875 | No: raises CW on every band | No | Read in code, high |
| Band power factor, filters, DACs, exp 2 bits | Only if CW and FM ran on different frequencies with a filter or row edge between | Same | Read in code, high (same frequency gives the same values) |
| CLK2 offset, BK4819 frequency | No: under 13 kHz apart, the same CLK2 | No | Inferred, medium |
| Baseband frequency (pitch against translate) | Could give the uniform part, not the band pattern | Could give all of 0.8 | Inferred; analog path not traced |
| HF strobe held low in CW (code 5 not latched) | Could, if code 5 sets a relay whose position changes a frequency-dependent loss | Could, smaller | Inferred, low: what the relay does is not known |
| Measurement set-up: CW keyed as characters on an averaging meter, CW on another frequency than FM, the tuner set for one mode's frequency | Could give 0.4 on any band | Could | Not recorded: the owner's note would settle it |
| FM from 28 MHz on its own path (10 m only) | Not 12 m (24.9 MHz) | Not these | Read in code, high |

## 3. Radio rows that would settle it (not run: no radio in this job)
Each one key-up at step 5 or lower, the owner there, the antenna through the ATU, CW with the key held down (not characters), the tuner not retuned between the two modes, our meter's forward and reflected read beside the owner's.
1. 40 m, one frequency (7.030 MHz): FM, then CW. During each: SWD reads of `ts.tx_power_factor` (equal or not only; it comes from calibration, so its value is not committed), `ts.tx_adj_gain_var[0..1]`, `ads.iq_phase_balance_tx[0..1]`, `ts.iq_freq_mode`, `ts.cw_sidetone_freq`, the expander caches for exp 2, 3, 5, 6 and 7, and the two DAC values. If CW is still 0.4 of FM here, the cause is in the radio; if not, it was the frequency or the tuner.
2. 12 m, one frequency (24.930 MHz): the same.
3. 80 m, one frequency (3.530 MHz): the same, as the control (expect about 0.8).
4. 40 m CW at sidetone 400 and then 1000 Hz, key held: a change with the pitch points at the baseband path.
5. Only if 1 shows the shortfall: the stock backup flashed, CW and FM on 40 m as row 1. The stock also holds the strobe low in CW; the same 0.4 there means the hardware path (or the stock's own CW path), not ours.
6. Only if 5 shows the shortfall on the stock too: a test image that pulses the HF strobe in CW (a build flag, coordinator's call), CW on 40 m as row 1.

## 3a. The owner's answers and the band defaults (follow-up, 16 Dec 2026)
The owner (about 04:25 UTC, through the coordinator): the CW key was held down; they "didn't check the frequency": they picked the band with the band button, then changed the mode, so FM and CW ran on whatever our band defaults are.
- What the band button sets: the band's saved dial, the last frequency used on that band (`pmr171_uikeys_glue.c:263-272` keeps the old band's dial, then `UiDriver_SelectBandMemory`, `ui_driver.c:3587`). The table below is the value only with no saved dial or after a settings reset: the band's start + 3 kHz (`ui_configuration.c:1001`, `radio_management.h:149`; band starts `radio_management.c:126-138`). Which dial each band held during the run: not known (read on the display or over SWD from `vfo[].band[].dial_value`).
- Starts + 3 kHz: 160 m 1.813, 80 m 3.503, 60 m 5.253, 40 m 7.003, 30 m 10.103, 20 m 14.003, 17 m 18.071, 15 m 21.003, 12 m 24.893, 10 m 28.003 MHz. If 10 m held 28.003, FM there went the BK4819-direct way (from 28 MHz) and CW through the IF.
- Changing the mode between FM and CW: the mode key sets a dial only for the digital modes with a dial table (`pmr171_modekey_glue.c:109`, `d.hz` 0 for CW and FM), so it leaves the dial where it is. Whether `UiDriver_SetDemodMode` then moves it: not read here, not known. In CW's default offset mode (`CW_OFFSET_USB_TX`, `radio_management.h:284`) the CW carrier goes out at the dial +- the pitch (750 Hz default), FM at the dial (section 1).
- What this changes: keying as characters is ruled out. A different frequency per mode is unlikely if `UiDriver_SetDemodMode` leaves the dial (a dial move under 1 kHz can't give 4 dB). Still open: the strobe, the baseband path, the tuner's state between the two modes. Rows 1-3 stand. Each row also records the dial shown, and runs at the band's dial as the owner had it as well as at the frequency given.

## 4. Found on the way (not changed; for a review)
- `ts+0x142`: `txcarrier.h:84` calls it the tune flag (`ts.tune`); `txswitch.h:96` and `pmr171_txswitch_glue.c:118` treat it as the SWR sweep; `docs/reports/hf-power.md:7` says it is not identified. If it is the tune flag, ours holds the HF strobe low in a CW TUNE where the stock pulses it.
- The TRANS_OFF choice differs: the gain takes it for every zero-IF mode (`tx_processor.c:312`), the phase only for CW (`audio_driver.c:1742`). DIGI at zero IF gets TRANS_OFF gain with TRANS_ON phase. Not a power cause.

## Checks
No code changed: no build, no host tests, no `tools/txtick` run.

## Next
Done: items 1-4 of the brief. Left: radio rows 1-3 above (they need the owner at the radio for each key-up). Exact next step: row 1 on 40 m, after reading `UiDriver_SetDemodMode` for a dial move.
