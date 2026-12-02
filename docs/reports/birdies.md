# birdies: report (2 Dec 2026)
Code read at fork 05908c8c. No code changed: the label fix is described, not made (a panelsim scene that runs a translate and checks the label text did not fit the call budget). Positions below are pixel estimates from the photo, good to about 1 kHz.

## 1. Labels and line: the labels are wrong, by the translate (12 kHz)

- The LO is the dial plus the translate: `radio_management.c:669` (`tune_freq += AudioDriver_GetTranslateFreq()`), and the default translate is -12 kHz (`audio_driver.h:530`, FREQ_IQ_CONV_M12KHZ). At 7.108 the LO is 7.096 MHz, and the spectrum's centre is the LO.
- The tuning line and passband: `ui_spectrum.c:288` puts the line at centre minus translate/hz_per_pixel, so 12 kHz right of centre. Right.
- UHSDR's own frequency bar adds the translate at `ui_spectrum.c:1974` (only when magnify is 0) and the CW dial offset at 1970. Right.
- Our edge labels (the `Pmr171MainView_Active()` branch) centre on the dial at `ui_spectrum.c:1934` (`fc = RadioManagement_GetRXDialFrequency()`) with neither. Wrong: 12 kHz high at magnify 0. The photo's true edges were 7.072 and 7.120.
- Fix (one line, 1934): `fc = dial + (ts.dmod_mode == DEMOD_CW ? RadioManagement_GetCWDialOffset() : 0) + (sd.magnify == 0 ? AudioDriver_GetTranslateFreq() : 0)`, as line 1970-1975 does. Test: a panelsim scene with `sim_translate_hz = -12000` (the stub at `tools/panelsim/main/stubs.c:71`) checking the printed labels are dial - 36 and dial + 12 kHz. The phone app's spectrum already counts the translate (`pmr171_cat_glue.c:430-433`).

## 2. The two traces, against the LO (true positions)

Trace A at LO -11.3 kHz (7.085), trace B at LO +20.0 kHz (7.116); the tuned line measures LO +11.4 (true +12). Fainter steady lines at LO -1.9 and LO +8.2. Staying put while tuning means they enter after the mixer, in the I/Q baseband; the zig-zag means a free-running source. Ranked:
1. A switching converter coupling into the I/Q op-amps, the codec's input or its reference (the supply bucks, the battery charger, the backlight's LED driver, the panel's own charge pump). Fits both: free-running, drifts with load and heat, and a triangle zig-zag is a converter's spread-spectrum dither. Its harmonics alias into the band near multiples of the codec's modulator clock (from MCLK 12.288 MHz). The hardware reference names only an LDO, so which converters the board has is unknown. Remedy: hardware filtering, or moving the passband away (translate +12k or +-6k), or a notch.
2. The fan motor's own commutation (its speed sets the frequency; our PG12 pattern runs on the 1500 Hz audio tick, so the PWM itself is steady). Fits the wander; only while the fan runs.
3. The display: the panel controller's internal oscillator (free-running) fits; the PD2 backlight PWM and the SPI/DMA bursts are locked to the MCU clock, so they would give steady combs, not zig-zags.
4. Unlikely: Si5351 spread spectrum (our driver never writes register 149; and a spread LO would wobble every station in step, while the faint lines stay straight); the MCU PLL's spread spectrum (never enabled outside HAL); codec clocks (locked to the MCU); the translate (applied after the spectrum tap; a DC or LO leak would sit at the centre, perhaps the LO -1.9 line); the IQ image of a fixed signal (would slide when tuning).

## 3. Tests for the owner (a minute each)

1. Tune 1 kHz up and down: traces hold on screen = baseband (as above); they slide = real RF signals.
2. Antenna off: they stay = inside the radio; they go = picked up from outside.
3. BACKLIGHT to its lowest, then full: they move or vanish = backlight driver or panel.
4. Fan forced off, then full (FAN-AUTO, FAN-EN-TEMP): they change = the fan.
5. On battery, then on the charger: they change = charger or supply converter.
6. Translate +12k or off: they keep their place from the screen centre = baseband (cause 1-3); at 0 offset a line = DC.
7. Look for faint mirrors at LO +11.3 and LO -20: present = coupling into I and Q unequally (baseband).

Next: make the line-1934 fix with the panelsim scene, then the owner runs tests 1-6 and the result picks the cause.

## birdies-2
- Fork `c3f4ceb7` (branch `birdies`): `ui_spectrum.c` edge labels centre on dial + CW offset (CW only) + translate (magnify 0 only), the sum of lines 1970-1975.
- Scene `lsbtr` (panelsim `sim_main.c`, `check.py`): LSB 7.108.000, magnify 0, `sim_translate_hz = -12000`. The scene format has no label-text check; I read the PNG: edge labels 7.072 and 7.120, tuning line at x=239, 79 px right of the centre (12 kHz).
- Check: panelsim `check.py` 33/33 scenes pass, 0 covers, 0 new fork warnings (after the merge-check lock). No ARM build.
- Slip: I first pushed the fork commit to a stray remote branch `pmr171-birdies` in the fork; it is the same commit, junk, delete with `git push origin --delete pmr171-birdies` in `uhsdr/` (needs your hand).
